"""Native screenshot receiver and image-translation queue."""
import hmac
import json
import os
import queue
import socket
import socketserver
import struct
import threading
import time
import uuid
import base64
import re
from pathlib import Path
from PIL import Image
import requests
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import native_control
import subtitle_bitmap
import layout_store

ROOT=Path(os.environ.get('VITATRANSLATE_DATA',str(Path(__file__).resolve().parents[2])))
HEADER=struct.Struct('!4s64s10I')
MAX_PIXELS=960*544
CAPTURE_LOCK=threading.RLock()
CAPTURE_FILE=re.compile(r'(native-[0-9a-f]{12})\.(?:app\.png|json|result\.json|png\.tmp|json\.tmp|result\.json\.tmp)\Z')

def prune_captures(directory,keep=None):
    """Only remove generated native capture files, never other user files."""
    with CAPTURE_LOCK:
        if keep is None:
            images=[p for p in directory.glob('native-*.app.png') if CAPTURE_FILE.fullmatch(p.name) and p.is_file() and not p.is_symlink()]
            if images:keep=max(images,key=lambda p:p.stat().st_mtime_ns).name.removesuffix('.app.png')
        removed=0
        for p in directory.iterdir():
            m=CAPTURE_FILE.fullmatch(p.name)
            if m and m[1]!=keep and p.is_file() and not p.is_symlink():
                p.unlink(missing_ok=True);removed+=1
        return removed


def read_exact(s,n):
    out=bytearray()
    while len(out)<n:
        part=s.recv(min(16384,n-len(out)))
        if not part: raise EOFError('truncated packet')
        out.extend(part)
    return bytes(out)


def parse_header(data,token):
    if len(data)==HEADER.size+8 and data[:4]==b'VTC2':
        meta=parse_header(b'VTC1'+data[4:HEADER.size],token)
        mode,effort=struct.unpack('!2I',data[HEADER.size:])
        if mode not in (0,1) or effort not in (0,1,2,3):raise ValueError('invalid translation options')
        # Accept the legacy mode bit, but always use image translation.
        meta.update(input_mode='image',reasoning_effort=('none','low','medium','high')[effort])
        return meta
    magic,auth,fw,fh,x,y,w,h,us,before,after,seq=HEADER.unpack(data)
    if magic!=b'VTC1' or not hmac.compare_digest(auth,token.encode()):
        raise ValueError('authentication failed')
    if not(0<fw<=960 and 0<fh<=544 and 0<w<=fw and 0<h<=fh and x+w<=fw and y+h<=fh and w*h<=MAX_PIXELS):
        raise ValueError('invalid geometry')
    return dict(frame_width=fw,frame_height=fh,bbox=[x,y,w,h],capture_us=us,free_before=before,free_after=after,sequence=seq)


def handle_packet(s,token,directory,prefix=None):
    start=time.monotonic()
    prefix=read_exact(s,4) if prefix is None else prefix
    size=HEADER.size+(8 if prefix[:4]==b'VTC2' else 0)
    meta=parse_header(prefix+read_exact(s,size-len(prefix)),token)
    x,y,w,h=meta['bbox'];raw=read_exact(s,w*h)
    meta.update(payload_bytes=len(raw),receive_ms=round((time.monotonic()-start)*1000,2))
    name='native-'+uuid.uuid4().hex[:12]
    # Maintain native frame coordinate system even for a cropped image.
    im=Image.new('L',(meta['frame_width'],meta['frame_height']),255)
    im.paste(Image.frombytes('L',(w,h),raw),(x,y))
    path=directory/(name+'.app.png');tmp=directory/(name+'.png.tmp')
    with CAPTURE_LOCK:
        im.save(tmp,format='PNG',compress_level=1);os.replace(tmp,path)
        meta['image_id']=path.name;meta['stored_ms']=round((time.monotonic()-start)*1000,2)
        atomic_json(directory/(name+'.json'),meta)
        prune_captures(directory,name)
    s.sendall(b'K')
    # The Vita measures connect + upload + save ACK using its own monotonic clock.
    # An absent telemetry tail never invalidates a successfully stored frame.
    s.settimeout(1)
    try:
        tail=read_exact(s,5)
        if tail[0:1]==b'T':meta['transport_rtt_us']=struct.unpack('!I',tail[1:])[0]
    except (OSError,EOFError):pass
    with CAPTURE_LOCK:
        if path.exists():atomic_json(directory/(name+'.json'),meta)
    return meta


TEXT_MAX=3072

def handle_text(s,token,directory):
    """VTT1: the console recognised the line itself. Store the text as a capture so
    the normal result path applies, but write no image and skip OCR on this side."""
    auth,job,length=struct.unpack('!64sII',read_exact(s,76))
    if not hmac.compare_digest(auth,token.encode()):raise ValueError('authentication failed')
    if not 0<length<=TEXT_MAX:raise ValueError('invalid text length')
    text=read_exact(s,length).decode('utf-8','replace').strip()
    name='native-'+uuid.uuid4().hex[:12]
    meta={'image_id':name+'.app.png','sequence':job,'text':text,'source':'local-ocr'}
    with CAPTURE_LOCK:
        atomic_json(directory/(name+'.json'),meta)
        prune_captures(directory,name)
    s.sendall(b'K')
    return meta


def handle_control(s,token):
    auth,stage,rc,last_job=struct.unpack('!64sIiI',read_exact(s,76))
    if not hmac.compare_digest(auth,token.encode()):raise ValueError('authentication failed')
    job=native_control.poll(stage,rc,last_job)
    s.sendall(struct.pack('!cI',b'C' if job else b'N',job))


RESULT_LONG_POLL=2.5   # seconds a result request may wait before answering "pending"

def result_reply(directory,job,custom,geometry):
    """The bytes to answer a VTR2, or None while the analysis is still running.

    Pulled out of handle_result so the long poll can ask repeatedly without
    re-doing the socket work."""
    # Match the exact capture ID, not the latest unrelated screenshot.
    for p in sorted(directory.glob('native-*.json'),key=lambda x:x.stat().st_mtime,reverse=True)[:200]:
        if p.name.endswith('.result.json'):continue
        try:meta=json.loads(p.read_text())
        except (OSError,ValueError):continue
        if meta.get('sequence')!=job:continue
        result=directory/(p.stem+'.result.json')
        if not result.exists():return None
        try:data=json.loads(result.read_text())
        except (OSError,ValueError):return None
        if data.get('status')=='ready':
            try:pages=subtitle_bitmap.render_custom(data['analysis'],*geometry) if custom else subtitle_bitmap.render_pages(data['analysis'])
            except (OSError,ValueError,KeyError):return b'E\x00'
            return b'R'+bytes([len(pages)])+b''.join(pages)
        if data.get('status') in ('error','superseded'):return b'E\x00'
        return None
    # Captures are recorded before ACK. Unknown/pruned jobs need not wait
    # for a result that cannot belong to a current capture.
    return b'P\x00'

def handle_result(s,token,directory,custom=False):
    auth,job=struct.unpack('!64sI',read_exact(s,68))
    if not hmac.compare_digest(auth,token.encode()):raise ValueError('authentication failed')
    geometry=struct.unpack('!3I',read_exact(s,12)) if custom else None
    if geometry:
        w,h,font=geometry
        if not(256<=w<=896 and w%8==0 and 96<=h<=256 and 16<=font<=36):raise ValueError('invalid geometry')
    # Hold the request until the analysis finishes: the Vita's TLS handshake costs
    # hundreds of milliseconds, so answering "pending" at once makes every poll pay
    # for another one. One held request is answered the moment the result exists.
    deadline=time.monotonic()+RESULT_LONG_POLL
    while True:
        reply=result_reply(directory,job,custom,geometry)
        if reply is not None:
            try:s.sendall(reply)
            except OSError:pass
            return
        if time.monotonic()>=deadline:break
        time.sleep(0.05)
    try:s.sendall(b'P\x00')
    except OSError:pass


def atomic_json(path,data):
    tmp=path.with_suffix(path.suffix+'.tmp');tmp.write_text(json.dumps(data,ensure_ascii=False,indent=2));os.replace(tmp,path)


def analyze_capture(meta,directory,translate=True):
    """Analyze after ACK, never block the Vita socket on AI inference."""
    name=meta['image_id'];path=directory/(name.removesuffix('.app.png')+'.result.json')
    text=meta.get('text')
    with CAPTURE_LOCK:
        image=directory/name
        if text is None and not image.is_file():return {'image_id':name,'status':'superseded'}
        # Hold the image in memory so replacing the previous disk capture cannot
        # invalidate an analysis that has already started.
        encoded=None if text is not None else base64.b64encode(image.read_bytes()).decode('ascii')
        atomic_json(path,{'image_id':name,'status':'processing'})
    try:
        if text is not None:
            # On-device OCR: the console already read the line, so only the
            # translation step runs (no image, no OCR on this side).
            payload={'text':text,'translate':translate}
        else:
            payload={'image_base64':encoded,'translate':translate,'input_mode':'image'}
            if 'input_mode' in meta:
                payload.update(reasoning_effort=meta['reasoning_effort'])
            x,y,w,h=meta['bbox']
            if (x,y,w,h)!=(0,0,meta['frame_width'],meta['frame_height']):
                payload['regions']=[{'bbox':[x,y,w,h],'orientation':'auto'}]
        port=int(os.environ.get('VITATRANSLATE_API_PORT','18765'))
        r=requests.post(f'http://127.0.0.1:{port}/api/analyze',json=payload,timeout=(5,255));r.raise_for_status()
        result={'image_id':name,'status':'ready','analysis':r.json()}
    except (requests.RequestException,ValueError) as e:
        result={'image_id':name,'status':'error','error':type(e).__name__}
    with CAPTURE_LOCK:
        if text is not None or image.is_file():atomic_json(path,result)
        else:return {'image_id':name,'status':'superseded'}
    return result


class AnalysisQueue:
    def __init__(self,directory,translate):
        self.directory=directory;self.translate=translate;self.jobs=queue.Queue(maxsize=1)
        self.worker=threading.Thread(target=self.run,daemon=True);self.worker.start()

    def submit(self,meta):
        # Latest pending capture wins; never accumulate unbounded requests.
        try:self.jobs.put_nowait(meta)
        except queue.Full:
            try:
                self.jobs.get_nowait();self.jobs.task_done()
            except queue.Empty:pass
            self.jobs.put_nowait(meta)

    def run(self):
        while True:
            meta=self.jobs.get()
            try:analyze_capture(meta,self.directory,self.translate)
            except (OSError,ValueError):pass
            finally:self.jobs.task_done()


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        if self.client_address[0]!=self.server.vita_ip:return
        self.request.settimeout(6)
        try:
            prefix=read_exact(self.request,4)
            if prefix==b'VTP1':
                handle_control(self.request,self.server.token)
                return
            if prefix==b'VTR1':
                handle_result(self.request,self.server.token,self.server.directory)
                return
            if prefix==b'VTS1':
                layout_store.exchange(self.request,self.server.token,read_exact)
                return
            if prefix==b'VTS3':
                layout_store.exchange_v3(self.request,self.server.token,read_exact)
                return
            if prefix not in (b'VTC1',b'VTC2'):raise ValueError('unknown protocol')
            meta=handle_packet(self.request,self.server.token,self.server.directory,prefix)
            print(json.dumps(meta),flush=True)
            if self.server.analysis is not None:self.server.analysis.submit(meta)
        except (OSError,EOFError,ValueError,struct.error):print('Rejected/failed capture',flush=True)


class Receiver(socketserver.TCPServer):
    allow_reuse_address=True


def main():
    cfg=json.loads((ROOT/'.private/native-capture.json').read_text())
    # Bind only the selected private LAN address, never the whole host or public interface.
    import ipaddress
    host=ipaddress.IPv4Address(cfg['host']);vita=ipaddress.IPv4Address(cfg['vita_ip'])
    if not host.is_private or not vita.is_private:raise ValueError('LAN only')
    import argparse
    parser=argparse.ArgumentParser();parser.add_argument('--capture-only',action='store_true');args=parser.parse_args()
    with Receiver((str(host),cfg['port']),Handler) as srv:
        srv.vita_ip=str(vita);srv.token=cfg['token'];srv.directory=ROOT/'captures'
        srv.analysis=None if args.capture_only else AnalysisQueue(srv.directory,True)
        print(f'Native receiver listening on {host}:{cfg["port"]} (only PSV source IP; authenticated, unencrypted LAN)',flush=True)
        srv.serve_forever()

if __name__=='__main__':main()
