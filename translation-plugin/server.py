"""Vita Translate: screenshot-only multimodal translation service."""
import base64
import io
import json
import os
import re
import subprocess
import threading
import time
import uuid
from pathlib import Path
from typing import Literal

import requests
from fastapi import FastAPI, HTTPException
from fastapi.responses import FileResponse
from pydantic import BaseModel, Field
from PIL import Image
import native_control
import groq_admin
import luna_backend
import prompt_store

ROOT = Path(os.environ.get('VITATRANSLATE_DATA',str(Path(__file__).resolve().parent.parent)))
HERE = Path(os.environ.get('VITATRANSLATE_RESOURCES',str(Path(__file__).resolve().parent)))
CAPTURES = ROOT / 'captures'
PRIVATE = ROOT / '.private'
MAX_IMAGE_BYTES = 5 * 1024 * 1024
MAX_REGIONS = 12
TRANSLATION_LOCK = threading.Lock()
IMAGE_PROMPT = prompt_store.DEFAULT_PROMPT
EFFORT_CAP={'none':384,'low':768,'medium':900,'high':900}
app = FastAPI(title='Vita Translate API', version='0.3.0', docs_url=None, redoc_url=None, openapi_url=None)


class Region(BaseModel):
    bbox: list[int] = Field(min_length=4, max_length=4)
    orientation: str = 'horizontal'


class Analyze(BaseModel):
    image_id: str | None = None
    image_base64: str | None = None
    # Text already recognised on the console (on-device OCR): no image is needed.
    text: str | None = Field(default=None, max_length=4000)
    regions: list[Region] = Field(default_factory=list, max_length=MAX_REGIONS)
    translate: bool = True
    context: str = Field(default='', max_length=3000)
    input_mode: Literal['ocr','image'] = 'image'  # Legacy clients may still send 'ocr'; ignored.
    reasoning_effort: Literal['none','low','medium','high'] = 'low'


def settings():
    # Local configuration is intentionally outside source control. Never return secrets.
    p = PRIVATE / 'translation.json'
    raw = json.loads(p.read_text()) if p.exists() else {}
    luna=groq_admin.read_json(PRIVATE/'luna-api.json',{}) or {}
    if luna.get('active') is True:
        # LunaTranslator keeps its own models, keys and prompt; we only relay text.
        return {'provider':'luna','base_url':luna.get('base_url',''),
                'translator':luna.get('translator',''),'model':'LunaTranslator','api_key':'',
                'timeout_seconds':max(5,min(240,int(luna.get('timeout_seconds',90))))}
    custom=groq_admin.read_json(PRIVATE/'custom-api.json',{}) or {}
    if custom.get('active') is True:
        return {'provider':'custom','base_url':custom.get('base_url',''),
                'model':custom.get('model',''),'api_key':custom.get('api_key',''),
                'extra_parameters':custom.get('extra_parameters',{}),
                'psv_reasoning_effort':custom.get('psv_reasoning_effort') is True,'timeout_seconds':45}
    cfg = {k: os.getenv(env) or raw.get(k, '') for k, env in
            [('base_url', 'PSV_TRANSLATION_BASE_URL'), ('model', 'PSV_TRANSLATION_MODEL'),
             ('api_key', 'PSV_TRANSLATION_API_KEY')]}
    cfg['provider'] = raw.get('provider', 'openai-compatible')
    cfg['timeout_seconds'] = max(5, min(240, int(raw.get('timeout_seconds', 45))))
    return cfg


def image_path(name):
    if not re.fullmatch(r'[A-Za-z0-9_.-]+\.png', name) or '..' in name:
        raise HTTPException(400, 'Invalid image ID')
    p = CAPTURES / name
    if not p.is_file() or p.is_symlink():
        raise HTTPException(404, 'Image not found')
    return p


def load_image(req):
    if bool(req.image_id) == bool(req.image_base64):
        raise HTTPException(400, 'Supply exactly one of image_id and image_base64')
    try:
        if req.image_id:
            data = image_path(req.image_id).read_bytes()
        else:
            if len(req.image_base64) > (MAX_IMAGE_BYTES * 4 // 3 + 8):
                raise ValueError('Image too large')
            data = base64.b64decode(req.image_base64, validate=True)
        if len(data) > MAX_IMAGE_BYTES:
            raise ValueError('Image too large')
        im = Image.open(io.BytesIO(data))
        if not (1 <= im.width <= 1920 and 1 <= im.height <= 1088):
            raise ValueError('Unsupported dimensions')
        return im.convert('RGB')
    except HTTPException:
        raise
    except Exception as e:
        raise HTTPException(400, 'Invalid image: ' + str(e)) from e


def run(args, timeout=25):
    return subprocess.run(args, capture_output=True, text=True, check=True, timeout=timeout).stdout


def upstream(cfg, prompt, data, effort='low', image_url=None):
    if cfg.get('provider')=='luna':
        return luna_backend.translate_image(cfg, image_url)
    headers = {'Content-Type': 'application/json'}
    if cfg['api_key']:
        headers['Authorization'] = 'Bearer ' + cfg['api_key']
    source = json.dumps(data, ensure_ascii=False)
    is_groq=cfg['provider']=='groq'
    if not all(cfg.get(k) for k in ('base_url','model','api_key')) or cfg['provider'] not in ('groq','custom') or (is_groq and (cfg['base_url'].rstrip('/') != 'https://api.groq.com/openai/v1' or cfg['model'] != 'qwen/qwen3.8-27b')):
        return {'translation':None,'translation_status':'not_configured'}
    if effort not in EFFORT_CAP or image_url is None:
        return {'translation':None,'translation_status':'api_error','error':'invalid_image_request'}
    payload = {'model':cfg['model'], 'stream':False, 'temperature':0.2,
               'reasoning_effort':effort,'max_completion_tokens':EFFORT_CAP[effort],
               'reasoning_format':'hidden',
               'messages':[{'role':'system','content':prompt},
                           {'role':'user','content':[{'type':'text','text':source},
                               {'type':'image_url','image_url':{'url':image_url}}]}]}
    if is_groq:
        try:
            request_key,request_seq=groq_admin.reserve(len((prompt+source).encode('utf-8'))+64+2048,EFFORT_CAP[effort])
            headers['Authorization']='Bearer '+request_key
        except groq_admin.RoutingLimit as e:
            return {'translation':None,'translation_status':'api_error','error':str(e),'retry_at':e.retry_at}
        except (OSError,ValueError):
            return {'translation':None,'translation_status':'api_error','error':'routing_unavailable'}
    else:
        for key in ('reasoning_effort','reasoning_format','max_completion_tokens','temperature'):
            payload.pop(key,None)
        extra=cfg.get('extra_parameters',{})
        if not isinstance(extra,dict) or {'model','messages','stream'} & extra.keys():
            return {'translation':None,'translation_status':'api_error','error':'invalid_extra_parameters'}
        try:json.dumps(extra,allow_nan=False)
        except (ValueError,TypeError):
            return {'translation':None,'translation_status':'api_error','error':'invalid_extra_parameters'}
        payload.update(extra)
        if cfg.get('psv_reasoning_effort') is True:
            payload['reasoning_effort']=effort
    try:
        response = requests.post(cfg['base_url'].rstrip('/') + '/chat/completions', headers=headers,
                                 json=payload, timeout=(3, cfg['timeout_seconds']), allow_redirects=False)
        if is_groq:
            rate_info=groq_admin.finish(request_seq,response)
            groq_admin.record(request_key,response)
            if response.status_code==429:
                return {'translation':None,'translation_status':'api_error','error':'rate_limit_exceeded','http_status':429,**rate_info}
        response.raise_for_status()
        choice=response.json()['choices'][0]
        if choice.get('finish_reason')!='stop':
            return {'translation':None,'translation_status':'api_error','error':'incomplete_response','output_limited':choice.get('finish_reason')=='length','lower_effort_available':is_groq and effort!='none'}
        value = choice['message']['content'].strip()
        if not value:
            raise ValueError('Empty translation')
    except requests.HTTPError as e:
        status_code = e.response.status_code if e.response is not None else None
        code = None
        try:
            body=e.response.json()
            detail=body.get('error')
            candidate=detail.get('code') if isinstance(detail,dict) else body.get('code')
            if type(candidate) is int and 0<=candidate<=999999999:candidate=str(candidate)
            if isinstance(candidate, str) and re.fullmatch(r'[a-zA-Z0-9_\-]{1,80}', candidate):
                code = candidate
        except (ValueError, AttributeError, TypeError):
            pass
        return {'translation': None, 'translation_status': 'api_error', 'error': code or 'HTTPError', 'http_status': status_code}
    except (requests.RequestException, ValueError, KeyError, IndexError, AttributeError) as e:
        # Avoid leaking headers, keys or remote response contents into the UI.
        return {'translation': None, 'translation_status': 'api_error', 'error': type(e).__name__}
    return {'translation': value, 'translation_status': 'translated'}


def translate_image(im, req, *, cfg=None):
    """One bounded image request per selected rectangle; never run OCR in this mode."""
    if cfg is None:cfg=settings()
    if cfg['provider'] not in ('groq','custom','luna'):raise HTTPException(503,'Image translation is not configured')
    regions=req.regions or [Region(bbox=[0,0,im.width,im.height],orientation='auto')]
    results=[];calls=0
    with TRANSLATION_LOCK:
        prompt=prompt_store.load(PRIVATE)
        for i,region in enumerate(regions):
            x,y,w,h=region.bbox
            if x<0 or y<0 or w<8 or h<8 or x+w>im.width or y+h>im.height:
                raise HTTPException(400,'Invalid image region')
            crop=im.crop((x,y,x+w,y+h))
            if max(crop.size)<=700:crop=crop.resize((w*2,h*2),Image.Resampling.LANCZOS)
            buf=io.BytesIO();crop.save(buf,format='PNG')
            data='data:image/png;base64,'+base64.b64encode(buf.getvalue()).decode('ascii')
            r={'bbox':region.bbox,'orientation':region.orientation,'text':'','confidence':None,'id':f'r{i+1}','engine':{'groq':'groq-vision','luna':'luna-ocr'}.get(cfg['provider'],'custom-vision')}
            result=upstream(cfg,prompt,{'context':req.context,'task':'辨識並翻譯此圖'},req.reasoning_effort,data);calls+=1
            if result['translation_status']=='translated':
                value=result['translation'].strip()
                if not value or value=='［無文字］':
                    result={'translation':None,'translation_status':'empty'}
                elif value.startswith(('{','[','```')):
                    result={'translation':None,'translation_status':'api_error','error':'invalid_image_response'}
                else:
                    result={'translation':value,'translation_status':'translated'}
            r.update(result);results.append(r)
            if result['translation_status']=='api_error':break
    return results,calls


@app.get('/api/status')
def status():
    cfg = settings()
    provider=cfg['provider']
    configured=(provider=='luna' and bool(cfg.get('base_url'))) or (
        provider in ('groq','custom') and bool(cfg['base_url'] and cfg['model'] and cfg['api_key']))
    return {'mode':'image', 'translation_configured': configured, 'model': cfg['model'] or None, 'provider': provider}


@app.get('/api/images')
def images():
    return {'images': [p.name for p in sorted(CAPTURES.glob('*.app.png'), key=lambda p: p.stat().st_mtime, reverse=True)][:100]}


@app.get('/api/image/{name}')
def image(name: str):
    return FileResponse(image_path(name), media_type='image/png')


@app.get('/api/native/latest')
def latest_native():
    paths=sorted(CAPTURES.glob('native-*.app.png'),key=lambda p:p.stat().st_mtime,reverse=True)
    if not paths:return {'image_id':None,'status':'empty'}
    p=paths[0];result=CAPTURES/(p.name.removesuffix('.app.png')+'.result.json')
    return json.loads(result.read_text()) if result.exists() else {'image_id':p.name,'status':'waiting'}


# Private workbench is opt-in; the public desktop server exposes no bridge routes.
if os.environ.get('VITATRANSLATE_PRIVATE_WORKBENCH')=='1':
    NATIVE_REQUEST_LOCK=threading.Lock()

    @app.get('/api/native/control')
    def native_status():
        return native_control.status()

    @app.post('/api/native/request')
    def native_request():
        with NATIVE_REQUEST_LOCK:
            try:job=native_control.request_capture()
            except RuntimeError as e:raise HTTPException(409,str(e))
        return {'job':job}

    @app.get('/api/native/job/{job}')
    def native_job(job:int):
        if not 0<job<=0xffffffff:raise HTTPException(400,'Invalid job ID')
        for p in sorted(CAPTURES.glob('native-*.json'),key=lambda x:x.stat().st_mtime,reverse=True)[:200]:
            if p.name.endswith('.result.json'):continue
            try:meta=json.loads(p.read_text())
            except (OSError,ValueError):continue
            if meta.get('sequence')==job:
                result=CAPTURES/(p.stem+'.result.json')
                return {**(json.loads(result.read_text()) if result.exists() else {'image_id':meta['image_id'],'status':'waiting'}),'capture':meta}
        s=native_control.status()
        if s.get('last_job')==job and s.get('stage')!=30 and s.get('rc',0)!=0:
            return {'status':'capture_error','diagnostic':s}
        return {'status':'waiting','diagnostic':s}

    @app.post('/api/capture')
    def capture():
        name='preview-'+uuid.uuid4().hex[:12]+'.png'
        path=CAPTURES/name
        try:
            run(['python3',str(ROOT/'vita.py'),'shot',str(path)],timeout=35)
        except (subprocess.SubprocessError,OSError):
            raise HTTPException(503,'PSV 截圖失敗：請確認 Agent Bridge、Wi-Fi 與主機未休眠')
        game=path.with_name(path.stem+'.app.png')
        return {'image_id':game.name if game.exists() else path.name,'game_plane':game.exists()}


def translate_detected_text(text, req, *, cfg=None):
    """On-device OCR path: the console already recognised the line, so only the
    translation step runs (no image decoding, no OCR)."""
    if cfg is None:cfg=settings()
    engine={'groq':'groq-vision','luna':'luna-ocr'}.get(cfg['provider'],'custom-vision')
    region={'bbox':[0,0,0,0],'orientation':'horizontal','text':text,'confidence':None,'id':'r1','engine':engine}
    if not req.translate:return [region],0
    if cfg['provider']=='luna':
        result=luna_backend.translate_only(cfg,text)
    else:
        result={'translation':None,'translation_status':'not_configured'}
    region.update(result)
    return [region],1


@app.post('/api/analyze')
def analyze(req: Analyze):
    start=time.perf_counter()
    # Text input from an on-device OCR pass: no image is uploaded at all.
    if req.text is not None:
        results,calls=translate_detected_text(req.text,req)
        return {'width':0,'height':0,'regions':results,
                'mode':'text','reasoning_effort':req.reasoning_effort,
                'detected_count':len(results),'translation_requests':calls,
                'total_ms':round((time.perf_counter()-start)*1000,1)}
    im=load_image(req)
    # Old plugins/clients can still send an OCR flag; only the image route runs.
    results,calls=translate_image(im,req) if req.translate else ([],0)
    return {'width':im.width,'height':im.height,'regions':results,
            'mode':'image','reasoning_effort':req.reasoning_effort,
            'detected_count':len(results),'translation_requests':calls,
            'total_ms':round((time.perf_counter()-start)*1000,1)}


if __name__ == '__main__':
    import uvicorn
    uvicorn.run(app, host='127.0.0.1', port=int(os.getenv('PSV_TRANSLATION_PORT', '18765')))
