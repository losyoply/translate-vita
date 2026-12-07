"""TLS ingress for PSV on a selected private IPv4 address."""
import json
import ipaddress
import os
import socketserver
import ssl
import struct
import time
from collections import deque
from pathlib import Path
import receiver
import layout_store
import groq_admin

ROOT=receiver.ROOT
PRIVATE=ROOT/'.private'

class DeadlineSocket:
    """Limit total request time, not only each socket recv timeout."""
    def __init__(self,s):
        self.s=s;self.end=time.monotonic()+15;self.timeout=6
    def settimeout(self,t):self.timeout=t
    def _limit(self):
        remaining=self.end-time.monotonic()
        if remaining<=0:raise TimeoutError('request deadline')
        self.s.settimeout(min(remaining,self.timeout))
    def recv(self,n):
        self._limit();return self.s.recv(n)
    def sendall(self,data):
        self._limit();return self.s.sendall(data)

class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        # Accept the configured Vita IPv4 or a loopback peer; authentication follows.
        if self.client_address[0] not in ('127.0.0.1',getattr(self.server,'vita_ip',''),self.server.server_address[0]):return
        self.request.settimeout(6)
        try:
            with self.server.context.wrap_socket(self.request,server_side=True) as raw:
                s=DeadlineSocket(raw)
                prefix=receiver.read_exact(s,4)
                if prefix==b'VTR1':
                    receiver.handle_result(s,self.server.token,self.server.directory)
                elif prefix==b'VTR2':
                    receiver.handle_result(s,self.server.token,self.server.directory,custom=True)
                elif prefix==b'VTS1':
                    layout_store.exchange(s,self.server.token,receiver.read_exact)
                elif prefix==b'VTS2':
                    layout_store.exchange_v2(s,self.server.token,receiver.read_exact)
                elif prefix==b'VTS3':
                    layout_store.exchange_v3(s,self.server.token,receiver.read_exact)
                elif prefix==b'VTK1':
                    # Separate admin capability, never the game capture token.
                    groq_admin.exchange(s,getattr(self.server,'admin_token',''),receiver.read_exact)
                elif prefix==b'VTK2':
                    groq_admin.exchange_v2(s,getattr(self.server,'admin_token',''),receiver.read_exact)
                elif prefix==b'VTT1':
                    # Local OCR: the console sends the recognised text, not the frame.
                    meta=receiver.handle_text(s,self.server.token,self.server.directory)
                    print(json.dumps(meta),flush=True)
                    self.server.analysis.submit(meta)
                elif prefix in (b'VTC1',b'VTC2'):
                    # Authenticate and validate before allocating payload or
                    # starting AI inference. Bound accepted captures to 12/minute.
                    header=prefix+receiver.read_exact(s,receiver.HEADER.size-4+(8 if prefix==b'VTC2' else 0))
                    receiver.parse_header(header,self.server.token)
                    now=time.monotonic()
                    while self.server.recent and now-self.server.recent[0]>=60:self.server.recent.popleft()
                    if len(self.server.recent)>=12:return
                    self.server.recent.append(now)
                    # handle_packet accepts a pre-read complete header.
                    meta=receiver.handle_packet(s,self.server.token,self.server.directory,header)
                    print(json.dumps(meta),flush=True)
                    self.server.analysis.submit(meta)
                else:
                    return
        except (OSError,EOFError,ValueError,struct.error):
            pass

def network_settings(cfg):
    """Explicit opt-in for legacy M4 Funnel; do not relax LAN defaults."""
    if os.environ.get('VITATRANSLATE_LOOPBACK_ONLY')=='1':
        return '127.0.0.1','127.0.0.1'
    bind=str(ipaddress.IPv4Address(cfg['bind_host']))
    if not (bind=='127.0.0.1' or any(ipaddress.IPv4Address(bind) in ipaddress.IPv4Network(n) for n in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16'))):raise ValueError('private IPv4 bind required')
    # Public desktop remote mode deliberately has no Vita LAN address.
    if bind=='127.0.0.1' and not cfg['vita_ip']:
        return bind,''
    return bind,str(ipaddress.IPv4Address(cfg['vita_ip']))

def create_server():
    cfg=json.loads((PRIVATE/'native-remote.json').read_text())
    if len(cfg['token'])!=64 or any(c not in '0123456789abcdef' for c in cfg['token']):
        raise ValueError('invalid remote access configuration')
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version=ssl.TLSVersion.TLSv1_2
    ctx.maximum_version=ssl.TLSVersion.TLSv1_2
    ctx.set_ciphers('ECDHE-ECDSA-AES128-GCM-SHA256')
    ctx.load_cert_chain(PRIVATE/'psv-tls-cert.pem',PRIVATE/'psv-tls-key.pem')
    bind,vita_ip=network_settings(cfg)
    srv=receiver.Receiver((bind,int(os.environ.get('VITATRANSLATE_GATEWAY_PORT','18767'))),Handler)
    srv.context=ctx;srv.token=cfg['token'];srv.directory=ROOT/'captures';srv.vita_ip=vita_ip
    srv.directory.mkdir(mode=0o700,exist_ok=True)
    admin=PRIVATE/'manager-admin.json'
    srv.admin_token=json.loads(admin.read_text())['token'] if admin.is_file() else ''
    srv.recent=deque();srv.analysis=receiver.AnalysisQueue(srv.directory,True)
    return srv

def main():
    with create_server() as srv:
        print('PSV TLS gateway ready',flush=True)
        srv.serve_forever()

if __name__=='__main__':main()
