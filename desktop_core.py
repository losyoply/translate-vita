"""Cross-platform desktop provisioning and service lifecycle, no SDK required."""
import datetime as dt
import ipaddress
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from urllib.parse import urlsplit

SOURCE=Path(__file__).resolve().parent
RESOURCE=Path(getattr(sys,'_MEIPASS',SOURCE))
if sys.platform=='darwin':
    DEFAULT_DATA=Path.home()/'Library/Application Support/VitaTranslate'
elif os.name=='nt':
    DEFAULT_DATA=Path(os.environ.get('LOCALAPPDATA',Path.home()/'AppData/Local'))/'VitaTranslate'
else:
    DEFAULT_DATA=Path.home()/'.local/share/VitaTranslate'
DATA=Path(os.environ.setdefault('VITATRANSLATE_DATA',str(DEFAULT_DATA)))
PRIVATE=DATA/'.private'
for p in (RESOURCE/'translation-plugin',RESOURCE/'translation-plugin/native-capture'):
    sys.path.insert(0,str(p))
os.environ.setdefault('VITATRANSLATE_RESOURCES',str(RESOURCE/'translation-plugin'))
import groq_admin as admin
import prompt_store
from rc_vpk import write_paired_vpk
from plugin_pairing import SLOT
from cryptography import x509
from cryptography.hazmat.primitives import hashes,serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import NameOID

PORT=int(os.environ.get('VITATRANSLATE_GATEWAY_PORT','18767'))
API_PORT=int(os.environ.get('VITATRANSLATE_API_PORT','18765'))
TARGET='tcp://127.0.0.1:18767'
ALLOWED_PORTS=(10000,8443,443)
LOG_MAX_BYTES=1024*1024
_LOG_LOCK=threading.Lock()

def append_log(path,data):
    """Keep a bounded recent tail, including while services run continuously."""
    with _LOG_LOCK:
        with path.open('a+b') as f:
            f.seek(0,os.SEEK_END)
            if f.tell()+len(data)>LOG_MAX_BYTES:
                keep=max(0,LOG_MAX_BYTES//2-len(data))
                f.seek(max(0,f.tell()-keep))
                tail=f.read(keep)
                f.seek(0);f.truncate();f.write(tail)
            f.write(data[-LOG_MAX_BYTES:])

class BoundedLogStream:
    encoding='utf-8'
    def __init__(self,path):self.path=path
    def write(self,value):
        append_log(self.path,value.encode('utf-8',errors='replace'));return len(value)
    def flush(self):pass
    def isatty(self):return False

def logged_process(cmd,path,**kwargs):
    process=subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL,**kwargs)
    def drain():
        with process.stdout as pipe:
            while True:
                chunk=pipe.read1(8192)
                if not chunk:break
                try:append_log(path,chunk)
                except OSError:pass # Keep draining even if disk writes fail.
    thread=threading.Thread(target=drain,daemon=True)
    thread.start()
    process.log_thread=thread
    return process

def initialize():
    for p in (DATA,PRIVATE,DATA/'captures',DATA/'logs'):
        p.mkdir(parents=True,exist_ok=True,mode=0o700)
    if os.name!='nt':
        PRIVATE.chmod(0o700)

def read(name,default=None):
    return admin.read_json(PRIVATE/name,default)

def save(name,value):
    initialize()
    admin.atomic_json(PRIVATE/name,value)

def safe_write(path,data):
    fd,tmp=tempfile.mkstemp(dir=path.parent,prefix='.vt-')
    try:
        with os.fdopen(fd,'wb') as f:f.write(data)
        os.replace(tmp,path)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)

def private_ip(value):
    ip=ipaddress.IPv4Address(value)
    if not any(ip in ipaddress.IPv4Network(n) for n in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')):
        raise ValueError('請使用私人區網 IPv4 位址。')
    return str(ip)

def guess_lan():
    try:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
            s.connect(('192.0.2.1',9))
            return private_ip(s.getsockname()[0])
    except (OSError,ValueError):return ''

def add_key(value):
    if not admin.KEY_RE.fullmatch(value):raise ValueError('API Key 格式不符。')
    initialize()
    if not admin.CONFIG.exists():
        save('translation.json',{'provider':'groq','base_url':'https://api.groq.com/openai/v1','model':'qwen/qwen3.8-27b','api_key':value,'api_keys':[value],'timeout_seconds':45})
    else:
        try:admin.pool_change(b'A',value)
        except ValueError as exc:raise ValueError('Key 重複、格式錯誤或已達 8 組。') from exc

def custom_profile():
    return read('custom-api.json',{}) or {}

def luna_profile():
    return read('luna-api.json',{}) or {}

def active_provider():
    if luna_profile().get('active') is True:return 'luna'
    return 'custom' if custom_profile().get('active') is True else 'groq'

def custom_api_config(base_url,model,api_key,extra_parameters=None,psv_reasoning_effort=False):
    base_url=base_url.strip().rstrip('/')
    model=model.strip()
    api_key=api_key.strip()
    try:
        url=urlsplit(base_url)
        valid=(url.scheme=='https' or (url.scheme=='http' and url.hostname in ('localhost','127.0.0.1','::1')))
        valid=valid and bool(url.hostname) and not (url.username or url.password or url.query or url.fragment) and not base_url.endswith('/chat/completions')
        _=url.port
    except ValueError:
        valid=False
    if not valid:raise ValueError('請輸入有效的 HTTPS Base URL（本機可使用 HTTP），不要包含 /chat/completions。')
    if not model or not api_key or any(c in api_key for c in '\r\n'):
        raise ValueError('請填寫模型名稱與 API Key。')
    if extra_parameters is None:extra_parameters={}
    if not isinstance(extra_parameters,dict) or any(not isinstance(k,str) for k in extra_parameters):
        raise ValueError('額外參數必須是 JSON 物件。')
    if {'model','messages','stream'} & extra_parameters.keys():
        raise ValueError('model、messages、stream 由程式管理，請勿重複設定。')
    try:json.dumps(extra_parameters,allow_nan=False)
    except (ValueError,TypeError) as exc:raise ValueError('額外參數包含無效的 JSON 值。') from exc
    return {'active':True,'base_url':base_url,'model':model,'api_key':api_key,'extra_parameters':extra_parameters,'psv_reasoning_effort':psv_reasoning_effort is True}

def save_custom_api(base_url,model,api_key,extra_parameters=None,psv_reasoning_effort=False):
    luna=luna_profile()
    if luna and luna.get('active') is True:save('luna-api.json',{**luna,'active':False})
    save('custom-api.json',custom_api_config(base_url,model,api_key,extra_parameters,psv_reasoning_effort))

def luna_api_config(base_url,translator='',timeout_seconds=90):
    """LunaTranslator keeps its own models and keys; only the endpoint is ours."""
    base_url=base_url.strip().rstrip('/')
    translator=translator.strip()
    if not base_url:raise ValueError('請輸入 LunaTranslator 服務位址，例如 http://127.0.0.1:2333。')
    try:
        url=urlsplit(base_url)
        valid=(url.scheme=='https' or (url.scheme=='http' and url.hostname in ('localhost','127.0.0.1','::1')))
        valid=valid and bool(url.hostname) and not (url.username or url.password or url.query or url.fragment)
        _=url.port
    except ValueError:
        valid=False
    if not valid:raise ValueError('請輸入有效的服務位址（本機可用 HTTP，例如 http://127.0.0.1:2333）。')
    if any(c in translator for c in '\r\n') or len(translator)>120:raise ValueError('翻譯器 ID 格式錯誤。')
    try:timeout=max(5,min(240,int(timeout_seconds)))
    except (TypeError,ValueError):timeout=90
    return {'active':True,'base_url':base_url,'translator':translator,'timeout_seconds':timeout}

def save_luna_api(base_url,translator='',timeout_seconds=90):
    profile=custom_profile()
    if profile and profile.get('active') is True:save('custom-api.json',{**profile,'active':False})
    save('luna-api.json',luna_api_config(base_url,translator,timeout_seconds))

def select_luna():
    profile=luna_profile()
    if not profile.get('base_url'):raise ValueError('請先設定 LunaTranslator 服務位址。')
    custom=custom_profile()
    if custom and custom.get('active') is True:save('custom-api.json',{**custom,'active':False})
    save('luna-api.json',{**profile,'active':True})

API_TEST_SENTENCE='明日もここで会いましょう。'

def api_test_feedback(result):
    state=result.get('translation_status')
    if state=='translated':
        return ('翻譯成功 · %.1f 秒'%result['elapsed'],' '.join(result['translation'].split())[:180])
    http=result.get('http_status')
    code=result.get('error') or state or 'unknown'
    hints={
        400:'檢查模型是否支援圖片輸入、額外參數是否相容。',
        401:'請確認 API Key 正確，且與服務站點相符。',
        402:'請確認帳戶餘額或模型使用權限。',
        403:'請檢查模型權限、帳戶或地區限制。',
        404:'請確認 Base URL 和完整 Model ID。',
        422:'請檢查 JSON 參數及圖片輸入格式。',
        429:'已達服務限額，請稍後再試。',
    }
    hint=hints.get(http)
    if not hint:
        if isinstance(http,int) and http>=500:hint='服務商暫時異常，請稍後再試。'
        else:hint={'incomplete_response':'輸出未完成，請檢查 token 上限或推理設定。','invalid_image_response':'模型回傳格式不符合純文字翻譯。','empty':'模型未辨識到測試圖片的文字。','ReadTimeout':'API 回應逾時，請確認模型與網路。','ConnectionError':'無法連接 API，請確認網路及 Base URL。'}.get(code,'請檢查 API 設定及服務商文件。')
    return (f"測試失敗 · {'HTTP '+str(http)+' · ' if http else ''}{code}",hint)

def test_api_translation(effort='low'):
    """Test the active saved provider using the same settings as game translation."""
    from PIL import Image,ImageDraw,ImageFont
    from subtitle_bitmap import FONT
    import server
    cfg=server.settings()
    # LunaTranslator keeps its models and keys inside Luna: only the endpoint is ours.
    required=('base_url',) if cfg.get('provider')=='luna' else ('base_url','model','api_key')
    if not api_configured() or not all(cfg.get(k) for k in required):
        raise ValueError('請先完成目前使用的 API 設定。')
    if sys.platform=='darwin':
        candidates=['/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc',FONT]
    elif os.name=='nt':
        fonts=Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'
        candidates=[fonts/'msgothic.ttc',fonts/'YuGothR.ttc',FONT]
    else:candidates=[FONT]
    for path in candidates:
        try:font=ImageFont.truetype(str(path),32);break
        except OSError:continue
    else:raise ValueError('找不到測試圖片所需的日文字型。')
    im=Image.new('RGB',(640,112),'#ffffff')
    ImageDraw.Draw(im).text((24,36),API_TEST_SENTENCE,font=font,fill='#172033')
    started=time.monotonic()
    regions,_=server.translate_image(im,server.Analyze(reasoning_effort=effort),cfg=cfg)
    return {**regions[0],'elapsed':time.monotonic()-started}

def select_groq():
    if not key_rows():raise ValueError('請先新增 Groq API Key，再啟用 Groq。')
    profile=custom_profile()
    if profile:save('custom-api.json',{**profile,'active':False})
    luna=luna_profile()
    if luna:save('luna-api.json',{**luna,'active':False})

def api_configured():
    if active_provider()=='luna':
        return bool(luna_profile().get('base_url'))
    if active_provider()=='custom':
        return all(custom_profile().get(k) for k in ('base_url','model','api_key'))
    return bool(key_rows())

def key_rows(*, reveal=False):
    cfg=read('translation.json',{})
    rows=[]
    for i,key in enumerate(admin.key_list(cfg),1):
        u=read('groq-usage-'+admin.identity(key)+'.json',{}) or {}
        # Older service versions store a single observation.
        if not u:
            last=read('groq-usage.json',{}) or {}
            if last.get('id')==admin.identity(key):u=last
        def display(v):
            return '—' if not isinstance(v,int) or v==admin.UNKNOWN else str(v)
        age=display(max(0,int(time.time())-u['at'])) if isinstance(u.get('at'),int) else '—'
        rows.append((i,key if reveal else key[-4:],display(u.get('remaining'))+'/'+display(u.get('limit')),display(u.get('tokens'))+'/'+display(u.get('token_limit')),display(u.get('http')),age))
    return rows

def delete_key(index):
    with admin.locked():
        cfg=read('translation.json',{})
        keys=admin.key_list(cfg)
        if not 0<=index<len(keys):raise ValueError('金鑰已變更，請重新整理。')
        removed=keys.pop(index)
        if cfg.get('api_key')==removed or not keys:cfg['api_key']=keys[0] if keys else ''
        cfg['api_keys']=keys
        save('translation.json',cfg)

def delete_key_value(value):
    """Delete the key displayed on a card, even if its position changed."""
    with admin.locked():
        cfg=read('translation.json',{})
        keys=admin.key_list(cfg)
        if value not in keys:raise ValueError('金鑰已變更，請重新整理。')
        keys.remove(value)
        if cfg.get('api_key')==value or not keys:cfg['api_key']=keys[0] if keys else ''
        cfg['api_keys']=keys
        save('translation.json',cfg)

def cert_point():
    initialize()
    cert=PRIVATE/'psv-tls-cert.pem'; key=PRIVATE/'psv-tls-key.pem'
    if cert.exists()!=key.exists():raise ValueError('TLS 憑證不完整，請還原備份。')
    if not cert.exists():
        k=ec.generate_private_key(ec.SECP256R1())
        name=x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,'VitaTranslate')])
        now=dt.datetime.now(dt.timezone.utc)
        c=(x509.CertificateBuilder().subject_name(name).issuer_name(name)
           .public_key(k.public_key()).serial_number(x509.random_serial_number())
           .not_valid_before(now-dt.timedelta(minutes=5)).not_valid_after(now+dt.timedelta(days=3650))
           .add_extension(x509.BasicConstraints(ca=True,path_length=None),critical=True).sign(k,hashes.SHA256()))
        safe_write(key,k.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
        safe_write(cert,c.public_bytes(serialization.Encoding.PEM))
    c=x509.load_pem_x509_certificate(cert.read_bytes())
    return c.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)

def normalize_dns(host):
    host=host.strip().lower().rstrip('.')
    if len(host)>253 or not host.endswith('.ts.net') or not all(re.fullmatch(r'[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?',x) for x in host.split('.')):
        raise ValueError('無法取得有效的 Tailscale 網域。')
    return host

def network_config(mode,host,vita='',port=PORT):
    if mode=='lan':
        host=private_ip(host);vita=private_ip(vita);port=PORT
        if host==vita:raise ValueError('電腦與 PSV IP 不可相同。')
        bind=host
    elif mode=='remote':
        host=normalize_dns(host);port=int(port);bind='127.0.0.1';vita=''
        if port not in ALLOWED_PORTS:raise ValueError('Funnel Port 不支援。')
    else:raise ValueError('不支援的連線模式。')
    old=read('native-remote.json',{}) or {}
    return {'token':old.get('token') or secrets.token_hex(32),'mode':mode,'bind_host':bind,'vita_ip':vita,'endpoint':host,'endpoint_port':port}

def configure(mode,host,vita='',port=PORT):
    cfg=network_config(mode,host,vita,port)
    cert_point()
    if not read('manager-admin.json'):save('manager-admin.json',{'token':secrets.token_hex(32)})
    save('native-remote.json',cfg)
    return cfg

def pairing_bytes(host,port,token,point):
    host=host.encode('ascii')
    if not 0<len(host)<256 or not 1<=int(port)<=65535 or not re.fullmatch(r'[0-9a-f]{64}',token) or len(point)!=65 or point[0]!=4:
        raise ValueError('連線設定格式錯誤。')
    return struct.pack('!4s256sH64s65s',b'VTN1',host,int(port),token.encode('ascii'),point)

def installer_variant(cfg):
    """Choose by saved connection information, independently of API setup."""
    if not cfg:return 'offline'
    try:
        if cfg.get('mode') not in ('lan','remote'):raise ValueError()
        pairing_bytes(cfg['endpoint'],cfg['endpoint_port'],cfg['token'],b'\x04'+b'\0'*64)
    except (KeyError,TypeError,ValueError,AttributeError):return 'offline'
    return 'full'

def export_files(destination,cfg=None,existing_only=False,assets=None,require_api=True):
    cfg=cfg or read('native-remote.json')
    if not cfg:raise ValueError('請先儲存連線設定。')
    if require_api and not api_configured():raise ValueError('請先完成 API 設定。')
    dest=Path(destination)
    dest.mkdir(parents=True,exist_ok=True,mode=0o700)
    if existing_only and not all((PRIVATE/n).is_file() for n in ('psv-tls-cert.pem','psv-tls-key.pem','manager-admin.json')):
        raise ValueError('既有配對憑證不完整，不會產生替代憑證。')
    point=cert_point()
    tokens={'vitatranslate-network.bin':cfg['token'],'vitatranslate-admin.bin':read('manager-admin.json')['token']}
    assets=Path(assets) if assets is not None else RESOURCE/'desktop-assets'
    base=assets/'VitaTranslate.vpk'
    plugin=assets/'psv_translate_capture_v11.suprx'
    if not plugin.is_file():plugin=assets/'psv_translate_capture_v10.suprx'
    if not plugin.is_file():plugin=assets/'psv_translate_capture_v08.suprx'
    if not base.is_file() or not plugin.is_file():raise ValueError('此版本缺少通用 PSV 安裝檔。')
    payload={}
    for name,token in tokens.items():payload['payload/'+name]=pairing_bytes(cfg['endpoint'],cfg['endpoint_port'],token,point)
    template=assets/'capture-pairing-template.zlib'
    if not template.is_file():raise ValueError('缺少 PSV 配對模板。')
    fd,tmp=tempfile.mkstemp(prefix='.vt-vpk-',dir=dest);os.close(fd)
    try:
        write_paired_vpk(base,plugin.read_bytes(),template.read_bytes(),payload['payload/vitatranslate-network.bin'],payload['payload/vitatranslate-admin.bin'],tmp)
        os.replace(tmp,dest/'VitaTranslate.vpk')
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
    return dest

def export_offline(destination,assets=None):
    """Copy the bundled, unpaired installer without touching API or pairing state."""
    assets=Path(assets) if assets is not None else RESOURCE/'desktop-assets'
    base=assets/'VitaTranslate.vpk'
    plugin=assets/'psv_translate_capture_v11.suprx'
    if not base.is_file() or not plugin.is_file():raise ValueError('此版本缺少通用 PSV 安裝檔。')
    with zipfile.ZipFile(base) as z:
        names=z.namelist()
        if len(names)!=len(set(names)) or any(n.startswith('payload/') for n in names) or not {'rc/plugin.suprx','rc/broker.skprx','hooks/profiles.vjhp','eboot.bin','sce_sys/param.sfo'}<=set(names):raise ValueError('離線安裝檔驗證失敗。')
        data=z.read('rc/plugin.suprx')
        if data!=plugin.read_bytes() or data.count(SLOT)!=1 or z.testzip() is not None:raise ValueError('離線安裝檔驗證失敗。')
    dest=Path(destination);dest.mkdir(parents=True,exist_ok=True,mode=0o700)
    safe_write(dest/'VitaTranslate-Offline.vpk',base.read_bytes())
    return dest

def tailscale_cli():
    found=shutil.which('tailscale')
    if found:return found
    for p in (Path('/Applications/Tailscale.app/Contents/MacOS/Tailscale'),Path(os.environ.get('ProgramFiles','C:/Program Files'))/'Tailscale/tailscale.exe'):
        if p.is_file():return str(p)
    raise ValueError('找不到 Tailscale。請先安裝官方桌面程式。')

def process_options():
    return {'creationflags':subprocess.CREATE_NO_WINDOW} if os.name=='nt' else {}

def tailscale_options():
    # The macOS bundle shares a binary between GUI and CLI. A GUI-launched
    # PyInstaller app lacks the terminal environment that selects CLI mode.
    options=process_options()
    if sys.platform=='darwin':
        options['env']={**os.environ,'TAILSCALE_BE_CLI':'1'}
    return options

def ts_json(*args):
    try:
        result=subprocess.run([tailscale_cli(),*args],capture_output=True,text=True,stdin=subprocess.DEVNULL,timeout=12,**tailscale_options())
    except subprocess.TimeoutExpired as exc:
        raise ValueError('Tailscale 回應逾時，請確認官方程式已登入並連線，再重試。') from exc
    if result.returncode:raise ValueError('Tailscale 未就緒，請先在官方程式登入。')
    try:data=json.loads(result.stdout)
    except (ValueError,TypeError) as exc:raise ValueError('Tailscale 未回傳有效的狀態，請確認官方程式已登入。') from exc
    if not isinstance(data,dict):raise ValueError('Tailscale 回傳的狀態格式不正確。')
    return data

def remote_host():
    status=ts_json('status','--json')
    if status.get('BackendState')!='Running':raise ValueError('請先在 Tailscale 登入並連線。')
    return normalize_dns(status.get('Self',{}).get('DNSName',''))

def existing_remote_config():
    """Discover the already configured background service without changing it."""
    cfg=read('native-remote.json') or {}
    if not re.fullmatch(r'[0-9a-f]{64}',cfg.get('token','')):
        raise ValueError('找不到既有翻譯服務的配對設定。')
    host=remote_host()
    status=ts_json('serve','status','--json')
    ports=[p for p in ALLOWED_PORTS if (status.get('TCP') or {}).get(str(p),{}).get('TCPForward')==f'127.0.0.1:{PORT}' and (status.get('AllowFunnel') or {}).get(f'{host}:{p}')]
    if len(ports)!=1:raise ValueError('無法辨識唯一的既有翻譯遠端通道。')
    return {**cfg,'mode':'remote','bind_host':'127.0.0.1','vita_ip':'','endpoint':host,'endpoint_port':ports[0]}

def port_in_use(config,port):
    if str(port) in (config.get('TCP') or {}):return True
    return any(port_in_use(c,port) for c in (config.get('Foreground') or {}).values())

def funnel_conflict(config,port):
    """Describe only the conflicting TCP listener, not other Serve mappings."""
    entries=[]
    def visit(node,scope):
        item=(node.get('TCP') or {}).get(str(port))
        if item is not None:
            public=any(k.endswith(':'+str(port)) and v for k,v in (node.get('AllowFunnel') or {}).items())
            entries.append({'port':port,'scope':scope,'mapping':item,'public':public})
        for session,child in (node.get('Foreground') or {}).items():visit(child,scope+[session])
    visit(config,[])
    if not entries:return None
    if len(entries)!=1:raise ValueError('此 Port 有多個衝突通道，請先在 Tailscale 手動處理。')
    return entries[0]

def foreground_owner(conflict):
    """Match an exact Tailscale CLI executable, command, port and TCP target."""
    import psutil
    cli=os.path.normcase(os.path.realpath(tailscale_cli()))
    port=str(conflict['port'])
    target=conflict['mapping'].get('TCPForward')
    if not target or conflict['mapping'].get('TerminateTLS'):return None
    command='funnel' if conflict['public'] else 'serve'
    matches=[]
    for proc in psutil.process_iter(['exe','cmdline','create_time']):
        try:
            exe=proc.info.get('exe');args=proc.info.get('cmdline') or []
            if not exe or os.path.normcase(os.path.realpath(exe))!=cli or len(args)<4 or args[1]!=command:continue
            if args[2:] not in ([f'--tcp={port}',f'tcp://{target}'],['--tcp',port,f'tcp://{target}']):continue
            matches.append({'pid':proc.pid,'created':proc.info['create_time']})
        except (psutil.NoSuchProcess,psutil.AccessDenied):continue
    return matches[0] if len(matches)==1 else None

def check_funnel_conflict(port,approved=None):
    conflict=funnel_conflict(ts_json('serve','status','--json'),port)
    if conflict is None:return None
    mapping=conflict['mapping']
    if not mapping.get('TCPForward') or mapping.get('TerminateTLS'):
        raise ValueError('此 Port 被其他類型的 Tailscale 通道佔用，請手動關閉該通道，程式不會修改它。')
    if conflict['scope']:
        conflict['owner']=foreground_owner(conflict)
        if not conflict['owner']:raise ValueError('找到前景通道，但無法唯一辨識其程序；請手動關閉，程式不會強制停止。')
    if approved!=conflict:return conflict
    if conflict['scope']:
        import psutil
        owner=conflict['owner']
        try:
            proc=psutil.Process(owner['pid'])
            if proc.create_time()!=owner['created'] or foreground_owner(conflict)!=owner:
                raise ValueError('佔用程序已變更，請重新啟用並確認。')
            proc.terminate()
            proc.wait(timeout=8)
        except psutil.NoSuchProcess:pass
        except (psutil.AccessDenied,psutil.TimeoutExpired) as exc:raise ValueError('無法正常停止佔用通道，請手動關閉；不會強制終止。') from exc
    else:
        command='funnel' if conflict['public'] else 'serve'
        result=subprocess.run([tailscale_cli(),command,'--bg','--yes',f'--tcp={port}','off'],capture_output=True,text=True,stdin=subprocess.DEVNULL,timeout=20,**tailscale_options())
        if result.returncode:raise ValueError('無法關閉該 Port 的通道，請手動處理。')
    for _ in range(20):
        current=funnel_conflict(ts_json('serve','status','--json'),port)
        if current is None:return None
        if current!= {k:v for k,v in conflict.items() if k!='owner'}:
            raise ValueError('Port 出現新的通道，請重新確認。')
        time.sleep(.2)
    raise ValueError('原通道尚未釋放，請手動關閉。')

def funnel_approval_url():
    log=DATA/'logs'/'funnel.log'
    if not log.exists():raise ValueError('請先按「啟用遠端通道」。')
    urls=re.findall(r'https://login\.tailscale\.com/[A-Za-z0-9_?&=./%+:-]+',log.read_text(encoding='utf-8',errors='replace'))
    if not urls:raise ValueError('沒有待批准的連結。請先測試連線；若失敗，再查看日誌。')
    return urls[-1]

def test_tls(cfg=None,remote=False):
    cfg=cfg or read('native-remote.json')
    if not cfg:raise ValueError('尚未儲存連線設定。')
    # Trust only our certificate, not the system CA set; no API key sent.
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.minimum_version=ctx.maximum_version=ssl.TLSVersion.TLSv1_2
    ctx.check_hostname=False
    ctx.load_verify_locations(cafile=str(PRIVATE/'psv-tls-cert.pem'))
    host,port=(cfg['endpoint'],cfg['endpoint_port']) if remote else (cfg['bind_host'],PORT)
    with socket.create_connection((host,port),timeout=8) as raw:
        with ctx.wrap_socket(raw,server_hostname=cfg['endpoint']):pass

class Services:
    def __init__(self):
        self.children=[]
        self.funnel=None
    def running(self):
        return len(self.children)==2 and all(p.poll() is None for p in self.children)
    def start(self):
        if self.running():return
        self.stop()
        cfg=read('native-remote.json')
        if not cfg or not api_configured():raise ValueError('請先設定連線與 API Key。')
        for addr,port in [('127.0.0.1',API_PORT),(cfg['bind_host'],PORT)]:
            with socket.socket() as probe:probe.bind((addr,port))
        from PIL import ImageFont
        from subtitle_bitmap import FONT
        ImageFont.truetype(FONT,24)
        for arg in ('--worker-api','--worker-gateway'):
            cmd=[sys.executable,arg] if getattr(sys,'frozen',False) else [sys.executable,str(SOURCE/'desktop.py'),arg]
            self.children.append(logged_process(cmd,DATA/'logs'/('api.log' if arg=='--worker-api' else 'gateway.log'),**process_options()))
        try:
            import requests
            for _ in range(50):
                if not self.running():raise ValueError('服務啟動失敗，請查看日誌。')
                try:
                    if requests.get(f'http://127.0.0.1:{API_PORT}/api/status',timeout=.5).ok:
                        test_tls(cfg);return
                except (OSError,requests.RequestException):pass
                time.sleep(.2)
            raise ValueError('服務啟動逾時。')
        except Exception:
            self.stop();raise
    def enable_funnel(self,approved=None):
        cfg=read('native-remote.json')
        if not self.running() or not cfg or cfg['mode']!='remote':raise ValueError('請先儲存遠端設定並啟動服務。')
        if self.funnel and self.funnel.poll() is None:return
        port=int(cfg['endpoint_port'])
        if cfg['endpoint']!=remote_host():raise ValueError('Tailscale 網域已變更，請重新儲存設定。')
        conflict=check_funnel_conflict(port,approved)
        if conflict:return conflict
        # Foreground tunnel lifetime is tied to this child, never reset other mappings.
        self.funnel=logged_process([tailscale_cli(),'funnel',f'--tcp={port}',TARGET],DATA/'logs'/'funnel.log',**tailscale_options())
        time.sleep(1)
        if self.funnel.poll() is not None:raise ValueError('Funnel 啟用未完成，請查看 funnel.log 並完成官方授權。')
    def stop_funnel(self):
        if self.funnel and self.funnel.poll() is None:
            self.funnel.terminate()
            try:self.funnel.wait(5)
            except subprocess.TimeoutExpired:self.funnel.kill();self.funnel.wait()
        self.funnel=None
    def stop(self):
        self.stop_funnel()
        for p in self.children:
            if p.poll() is None:p.terminate()
        for p in self.children:
            try:p.wait(4)
            except subprocess.TimeoutExpired:p.kill();p.wait()
        self.children=[]


class BackgroundServices:
    """Adapter for an existing macOS LaunchAgent installation; same UI and pairing."""
    funnel=None
    labels=('local.psv.translation','local.psv.tls-gateway')
    def __init__(self):
        self.domain=f'gui/{os.getuid()}'
        self.agents=Path.home()/'Library/LaunchAgents'
        self.cfg=read('native-remote.json') or {}
        if not self.cfg.get('mode'):
            try:self.cfg=existing_remote_config()
            except (ValueError,OSError,subprocess.SubprocessError):pass
    def config(self):
        cfg=read('native-remote.json') or {}
        if cfg.get('mode'):return cfg
        if self.cfg.get('mode'):return self.cfg
        return existing_remote_config()
    def _launch(self,*args,check=True):
        r=subprocess.run(['/bin/launchctl',*args],capture_output=True,text=True,timeout=20)
        if check and r.returncode:raise ValueError('背景服務操作失敗：'+(r.stderr.strip() or args[0])[:180])
        return r.returncode==0
    def loaded(self,label):return self._launch('print',self.domain+'/'+label,check=False)
    def _boot(self,label):
        if not self.loaded(label):self._launch('bootstrap',self.domain,str(self.agents/(label+'.plist')))
    def _out(self,label):
        if self.loaded(label):self._launch('bootout',self.domain+'/'+label)
    def running(self):
        import requests
        try:return requests.get(f'http://127.0.0.1:{API_PORT}/api/status',timeout=.4).ok
        except requests.RequestException:return False
    def _wait_gateway(self,cfg):
        for _ in range(30):
            try:test_tls(cfg,remote=False);return
            except OSError:time.sleep(.2)
        raise ValueError('背景 TLS 服務未就緒。')
    def start(self):
        cfg=self.config()
        for label in self.labels:self._boot(label)
        self._wait_gateway(cfg)
        for _ in range(20):
            if self.running():return
            time.sleep(.2)
        raise ValueError('翻譯服務啟動失敗，請查看服務日誌。')
    def stop(self):
        self.stop_funnel()
        for label in reversed(self.labels):self._out(label)
    def _mapping(self,cfg):
        if cfg.get('mode')!='remote':return False
        p=cfg['endpoint_port'];s=ts_json('serve','status','--json')
        return (s.get('TCP') or {}).get(str(p),{}).get('TCPForward')==f'127.0.0.1:{PORT}' and bool((s.get('AllowFunnel') or {}).get(f"{cfg['endpoint']}:{p}"))
    def _funnel_command(self,port,enable):
        args=[tailscale_cli(),'funnel','--bg','--yes',f'--tcp={port}',TARGET if enable else 'off']
        r=logged_process(args,DATA/'logs'/'funnel.log',**tailscale_options())
        try:r.wait(20)
        except subprocess.TimeoutExpired:r.kill();r.wait();raise
        finally:r.log_thread.join(2)
        if r.returncode:raise ValueError('遠端通道操作失敗，請查看 funnel.log。')
    def enable_funnel(self,approved=None):
        cfg=self.config()
        if not self.running() or cfg['mode']!='remote':raise ValueError('請先儲存遠端設定並啟動服務。')
        if cfg['endpoint']!=remote_host():raise ValueError('Tailscale 網域已變更，請重新儲存設定。')
        if self._mapping(cfg):return
        p=cfg['endpoint_port']
        conflict=check_funnel_conflict(p,approved)
        if conflict:return conflict
        self._funnel_command(p,True)
        if not self._mapping(cfg):raise ValueError('遠端通道尚未啟用，請查看日誌。')
    def stop_funnel(self):
        cfg=self.config()
        if self._mapping(cfg):
            if not (read('native-remote.json') or {}).get('mode'):save('native-remote.json',cfg)
            self._funnel_command(cfg['endpoint_port'],False)
            if self._mapping(cfg):raise ValueError('遠端通道尚未關閉。')
        self.cfg=cfg
    def apply_network(self,mode,host,vita,port):
        import plistlib
        new=network_config(mode,host,vita,port)
        old=self.config()
        if new==old:
            if read('native-remote.json')!=new:save('native-remote.json',new)
            self.cfg=new;return new
        if not all((PRIVATE/n).is_file() for n in ('psv-tls-cert.pem','psv-tls-key.pem','manager-admin.json')):raise ValueError('既有配對憑證不完整。')
        label=self.labels[1];plist=self.agents/(label+'.plist');config=PRIVATE/'native-remote.json'
        orig_plist=plist.read_bytes();orig_config=config.read_bytes()
        saved=plistlib.loads(orig_plist);env=saved.setdefault('EnvironmentVariables',{})
        if new['mode']=='remote':env['VITATRANSLATE_LOOPBACK_ONLY']='1'
        else:env.pop('VITATRANSLATE_LOOPBACK_ONLY',None)
        was_loaded=self.loaded(label)
        old_funnel=self._mapping(old) if old.get('mode')=='remote' else False
        remove_funnel=old_funnel and (new['mode']!='remote' or old['endpoint_port']!=new['endpoint_port'] or old['endpoint']!=new['endpoint'])
        backup=PRIVATE/('network-backup-'+dt.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
        backup.mkdir(mode=0o700);safe_write(backup/'native-remote.json',orig_config);safe_write(backup/plist.name,orig_plist)
        removed=False;changed=False
        try:
            if remove_funnel:
                self._funnel_command(old['endpoint_port'],False);removed=True
            self._out(label);changed=True
            safe_write(plist,plistlib.dumps(saved));save('native-remote.json',new)
            if was_loaded:self._boot(label);self._wait_gateway(new)
            self.cfg=new;return new
        except Exception as exc:
            try:
                if changed:
                    self._out(label);safe_write(plist,orig_plist);safe_write(config,orig_config)
                    if was_loaded:self._boot(label);self._wait_gateway(old)
                if removed:self._funnel_command(old['endpoint_port'],True)
                self.cfg=old
            except Exception as rollback:raise ValueError('套用失敗，回復未完成；備份位於 '+str(backup)) from rollback
            raise ValueError('套用失敗，已還原原本設定：'+str(exc)) from exc


FONT_SAMPLES={
    'traditional':'繁體中文：這是遊戲字幕測試。\n龍、鬱、龜、醫、體、譯、戀、邊、臺灣。\n「你願意和我一起走嗎？」',
    'simplified':'简体中文：这是游戏字幕测试。\n龙、郁、龟、医、体、译、恋、边、台湾。\n「你愿意和我一起走吗？」',
}

def font_preview(value,size=26):
    """Use exactly the normal subtitle rasterizer, with no API or PSV access."""
    from PIL import Image, ImageFont
    from subtitle_bitmap import FONT,render_custom
    value=value.strip()
    if not value:raise ValueError('請輸入測試文字。')
    if len(value)>500:raise ValueError('預覽文字最多 500 字。')
    width,height=864,144
    font=ImageFont.truetype(FONT,size,index=0)
    # Compare the glyph bitmap and metrics against a Unicode noncharacter.
    # This is a heuristic, not a substitute for checking the visual preview.
    def signature(ch):
        mask=font.getmask(ch,mode='1');return mask.size,bytes(mask),font.getlength(ch)
    missing=signature(chr(0x10ffff))
    suspects=''.join(ch for ch in dict.fromkeys(value) if not ch.isspace() and signature(ch)==missing)
    images=[Image.frombytes('1',(width,height),raw) for raw in render_custom({'regions':[{'translation':value}]},width,height,size)]
    return images,Path(FONT).name,' '.join(font.getname()),suspects
