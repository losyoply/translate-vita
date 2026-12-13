"""Groq credentials, fixed-order allocation and upstream rate-limit handling."""
import hashlib
import hmac
import json
import os
import re
import struct
import tempfile
import time
if os.name=='nt':
    import msvcrt
else:
    import fcntl
from contextlib import contextmanager
from pathlib import Path

ROOT=Path(os.environ.get('VITATRANSLATE_DATA',str(Path(__file__).resolve().parent.parent)))
PRIVATE=ROOT/'.private'
CONFIG=PRIVATE/'translation.json'
USAGE=PRIVATE/'groq-usage.json'
ROUTING=PRIVATE/'groq-routing.json'
LOCK=PRIVATE/'groq-routing.lock'
KEY_RE=re.compile(r'gsk_[A-Za-z0-9]{20,120}\Z')
UNKNOWN=0xffffffff
MAX_KEYS=8
MAX_EVENTS=10000
RATE_HISTORY=100

@contextmanager
def locked():
    fd=os.open(LOCK,os.O_CREAT|os.O_RDWR,0o600)
    try:
        if os.name=='nt':
            if os.fstat(fd).st_size==0:os.write(fd,b'\0')
            os.lseek(fd,0,os.SEEK_SET)
            msvcrt.locking(fd,msvcrt.LK_LOCK,1)
        else:fcntl.flock(fd,fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)

def read_json(path,default):
    try:return json.loads(path.read_text())
    except FileNotFoundError:return default

class RoutingLimit(Exception):
    def __init__(self,message,retry_at=None):
        super().__init__(message)
        self.retry_at=retry_at

def key_cooldowns(state,ids,now):
    cooldowns={k:v for k,v in state.get('key_blocked_until',{}).items()
               if k in ids and isinstance(v,(int,float)) and v>now}
    # Older releases stored a single cooldown for the last routed request.
    legacy=state.pop('blocked_until',0)
    last=state.get('last')
    if last in ids and isinstance(legacy,(int,float)) and legacy>now:
        cooldowns[last]=max(cooldowns.get(last,0),legacy)
    state['key_blocked_until']=cooldowns
    return cooldowns

def reserve(input_estimate,output_cap=None):
    """Allocate in fixed order; respect upstream cooldown without local quota estimates."""
    with locked():
        cfg=json.loads(CONFIG.read_text())
        if cfg.get('provider')!='groq':raise ValueError('unexpected provider')
        keys=key_list(cfg)
        if not keys:raise ValueError('no keys configured')
        now=time.time()
        state=read_json(ROUTING,{})
        events=[e for e in state.get('events',[]) if e['at']>now-86400][-(MAX_EVENTS-1):]
        state['events']=events
        # An omitted API output cap is unknown, not a zero-token limit.
        # Before upstream usage arrives, only the input can be estimated.
        estimate=int(input_estimate)+(int(output_cap) if output_cap is not None else 0)
        ids=[identity(k) for k in keys]
        cooldowns=key_cooldowns(state,ids,now)
        last=state.get('last')
        start=(ids.index(last)+1)%len(keys) if last in ids else 0
        index=next((i for i in ((start+n)%len(keys) for n in range(len(keys)))
                    if ids[i] not in cooldowns),None)
        if index is None:
            atomic_json(ROUTING,state)
            raise RoutingLimit('all_keys_rate_limit_cooldown',min(cooldowns.values()))
        seq=int(state.get('seq',0))+1
        key=keys[index]
        events.append({'at':now,'seq':seq,'id':ids[index],'tokens':estimate,'output':output_cap})
        state.update(events=events,last=ids[index],seq=seq)
        atomic_json(ROUTING,state)
        return key,seq

def finish(seq,response):
    with locked():
        state=read_json(ROUTING,{})
        rate_info={}
        if response.status_code==429:
            retry=number(response.headers.get('retry-after'))
            wait=60 if retry==UNKNOWN else max(1,retry)
            event=next((e for e in state.get('events',[]) if e['seq']==seq),None)
            if event:
                cooldowns=state.setdefault('key_blocked_until',{})
                key_id=event['id']
                cooldowns[key_id]=max(cooldowns.get(key_id,0),time.time()+wait)
                ids=[identity(k) for k in key_list(read_json(CONFIG,{}))]
                now=time.time()
                rate_info={'rate_reason':rate_limit_reason(response)['reason'],
                           'retry_at':cooldowns[key_id]}
                if key_id in ids:rate_info['key_number']=ids.index(key_id)+1
                if ids and all(cooldowns.get(k,0)>now for k in ids):
                    rate_info['all_keys_retry_at']=min(cooldowns[k] for k in ids)
        try:
            usage=response.json().get('usage',{})
            total=number(usage.get('total_tokens'))
            output=number(usage.get('completion_tokens'))
        except (ValueError,TypeError,AttributeError):
            total=output=UNKNOWN
        if total!=UNKNOWN and output!=UNKNOWN:
            for e in state.get('events',[]):
                if e['seq']==seq:
                    e.update(tokens=total,output=output)
                    break
        atomic_json(ROUTING,state)
        return rate_info

def atomic_json(path,obj):
    fd,name=tempfile.mkstemp(dir=path.parent,prefix='.groq-')
    try:
        with os.fdopen(fd,'w') as f:
            json.dump(obj,f);f.flush();os.fsync(f.fileno())
        os.replace(name,path)
    finally:
        if os.path.exists(name):os.unlink(name)

def identity(key):
    return hashlib.sha256(key.encode()).hexdigest()

def number(value):
    try:
        n=int(value)
        return n if 0<=n<UNKNOWN else UNKNOWN
    except (ValueError,TypeError):return UNKNOWN

def rate_limit_reason(response):
    """Extract quota diagnostics only; never store arbitrary upstream text or credentials."""
    try:
        detail=response.json().get('error',{})
        if not isinstance(detail,dict):detail={}
        message=detail.get('message','')
        if not isinstance(message,str):message=''
    except (ValueError,TypeError,AttributeError):
        message='';detail={}
    reason='unknown'
    for name,pattern in [('TPD',r'\bTPD\b|tokens? per day'),('TPM',r'\bTPM\b|tokens? per minute'),
                         ('RPD',r'\bRPD\b|requests? per day'),('RPM',r'\bRPM\b|requests? per minute')]:
        if re.search(pattern,message,re.I):reason=name;break
    result={'reason':reason,'code':detail.get('code') if detail.get('code') in ('rate_limit_exceeded','rate_limit_error','insufficient_quota') else 'unknown'}
    for field in ('limit','used','requested'):
        match=re.search(r'\b'+field+r'\s*[:=]?\s*([0-9][0-9,]*)',message,re.I)
        if match:result['quota_'+field]=number(match.group(1).replace(',',''))
    for kind in ('requests','tokens'):
        value=response.headers.get('x-ratelimit-reset-'+kind,'')
        if isinstance(value,str) and re.fullmatch(r'[0-9hmsd.]{1,32}',value):result['reset_'+kind]=value
    return result

def record(key,response):
    # Never persist the secret or response body. Best effort quota telemetry.
    try:
        h=response.headers
        observed={'id':identity(key),'at':int(time.time()),
            'remaining':number(h.get('x-ratelimit-remaining-requests')),
            'limit':number(h.get('x-ratelimit-limit-requests')),
            'tokens':number(h.get('x-ratelimit-remaining-tokens')),
            'token_limit':number(h.get('x-ratelimit-limit-tokens')),
            'http':response.status_code,'retry':number(h.get('retry-after'))}
        with locked():
            atomic_json(USAGE,observed)
            atomic_json(USAGE.with_name('groq-usage-'+identity(key)+'.json'),observed)
            if response.status_code==429:
                history_path=USAGE.with_name('groq-rate-limits.json')
                history=read_json(history_path,[])
                history=[e for e in history if e.get('at',0)>time.time()-7*86400]
                history.append({**observed,**rate_limit_reason(response)})
                atomic_json(history_path,history[-RATE_HISTORY:])
            active={identity(k) for k in key_list(read_json(CONFIG,{}))}
            for p in USAGE.parent.glob('groq-usage-*.json'):
                if re.fullmatch(r'groq-usage-[0-9a-f]{64}\.json',p.name) and p.stem.removeprefix('groq-usage-') not in active:
                    p.unlink(missing_ok=True)
    except OSError:pass

def status():
    custom=read_json(PRIVATE/'custom-api.json',{}) or {}
    cfg={} if custom.get('active') is True else read_json(CONFIG,{})
    key=cfg.get('api_key','') if cfg.get('provider')=='groq' else ''
    try:u=read_json(USAGE.with_name('groq-usage-'+identity(key)+'.json'),None)
    except (OSError,ValueError):u=None
    if u is None:
        try:u=json.loads(USAGE.read_text())
        except (OSError,ValueError):u={}
    if not key or u.get('id')!=identity(key):u={}
    age=max(0,int(time.time())-u['at']) if isinstance(u.get('at'),int) else UNKNOWN
    suffix=key[-4:].encode('ascii') if KEY_RE.fullmatch(key) else b'----'
    return struct.pack('!c4s7I',b'K',suffix,number(u.get('remaining')),number(u.get('limit')),
        number(u.get('tokens')),number(u.get('token_limit')),number(age),number(u.get('http')),number(u.get('retry')))

def replace(key):
    if not KEY_RE.fullmatch(key):raise ValueError('invalid key')
    cfg=json.loads(CONFIG.read_text())
    if cfg.get('provider')!='groq' or cfg.get('base_url')!='https://api.groq.com/openai/v1':
        raise ValueError('unexpected provider')
    keys=key_list(cfg)
    old=cfg.get('api_key','')
    keys=[k for k in keys if k not in (old,key)]
    cfg['api_keys']=[key,*keys][:MAX_KEYS]
    cfg['api_key']=key
    atomic_json(CONFIG,cfg)

def key_list(cfg):
    out=[]
    for k in [*cfg.get('api_keys',[]),cfg.get('api_key','')]:
        if isinstance(k,str) and KEY_RE.fullmatch(k) and k not in out:out.append(k)
    return out[:MAX_KEYS]

def pool_status():
    custom=read_json(PRIVATE/'custom-api.json',{}) or {}
    cfg={} if custom.get('active') is True else read_json(CONFIG,{})
    keys=view_order(cfg)
    # Selected quota view is first; routing order is independent.
    return status()+bytes([len(keys)])+b''.join(k[-4:].encode('ascii') for k in keys).ljust(MAX_KEYS*4,b'-')

def view_order(cfg):
    keys=key_list(cfg)
    active=cfg.get('api_key','')
    return ([active]+[k for k in keys if k!=active]) if active in keys else keys

def pool_change(op,value):
    with locked():
        _pool_change(op,value)

def _pool_change(op,value):
    cfg=json.loads(CONFIG.read_text())
    if cfg.get('provider')!='groq' or cfg.get('base_url')!='https://api.groq.com/openai/v1':
        raise ValueError('unexpected provider')
    keys=key_list(cfg)
    if op==b'A':
        if not KEY_RE.fullmatch(value) or value in keys or len(keys)>=MAX_KEYS:raise ValueError('invalid or duplicate key')
        keys.append(value)
        if not cfg.get('api_key'):cfg['api_key']=value
    elif op in (b'U',b'D'):
        visible=view_order(cfg)
        if not 0<=value<len(visible):raise ValueError('invalid index')
        if op==b'U':cfg['api_key']=visible[value]
        elif value==0 or len(keys)<2:raise ValueError('cannot delete active key')
        else:keys.remove(visible[value])
    else:raise ValueError('invalid operation')
    cfg['api_keys']=keys
    atomic_json(CONFIG,cfg)

def exchange_v2(s,token,read_exact):
    if not token or not hmac.compare_digest(read_exact(s,64),token.encode()):raise ValueError('authentication failed')
    op=read_exact(s,1)
    if op in (b'U',b'D'):pool_change(op,read_exact(s,1)[0])
    elif op!=b'G':raise ValueError('invalid operation')
    s.sendall(pool_status())

def exchange(s,token,read_exact):
    if not token or not hmac.compare_digest(read_exact(s,64),token.encode()):raise ValueError('authentication failed')
    op=read_exact(s,1)
    if op!=b'G':raise ValueError('invalid operation')
    s.sendall(status())
