#!/usr/bin/env python3
"""Convert a strictly declarative custom JSON rule to a Rubi wire profile.
The game still checks actual title, exact APP_VER, NID, 16 instruction bytes
and the conservative placement allow-list. A valid file is not proof a hook works.
"""
import argparse, json, re, struct
from pathlib import Path

FIELDS={'module_nid','offset','thumb','register','encoding','signature','version','read','padding'}
def hx(s):
    if not isinstance(s,str) or not re.fullmatch(r'0x[0-9a-fA-F]{1,8}',s):raise ValueError('expected 0x hex string')
    return int(s,16)
def convert(obj, revision):
    if set(obj)!={'title_id','sites'} or not re.fullmatch(r'[A-Z0-9]{9}',obj['title_id']):raise ValueError('title/schema')
    sites=obj['sites'];rows=[];offsets=[]
    if not isinstance(sites,list) or not 1<=len(sites)<=8:raise ValueError('site count')
    for s in sites:
        if set(s)!=FIELDS:raise ValueError('site fields')
        nid,off=hx(s['module_nid']),hx(s['offset']);thumb=s['thumb'];reg=s['register'];pad=s['padding']
        if type(thumb)!=bool or type(reg)!=int or type(pad)!=int or not nid or not 0<=off<=0x3ffffff0 or off%(2 if thumb else 4) or not 0<=reg<=12 or not -4096<=pad<=4096 or any(abs(off-o)<16 for o in offsets):raise ValueError('site limits')
        sig=s['signature'];ver=s['version']
        if not isinstance(sig,str) or not re.fullmatch(r'[0-9a-fA-F]{32}',sig) or not isinstance(ver,str) or not re.fullmatch(r'[0-9]{2}\.[0-9]{2}',ver) or ver=='00.00':raise ValueError('signature/version')
        enc={'UTF-8':1,'UTF-16LE':2,'CP932':3}[s['encoding']];read={'string':0,'deref':1}[s['read']]
        rows.append(struct.pack('<IIi4B16sBBH',nid,off,pad,int(thumb),reg,enc,16,bytes.fromhex(sig),0,read,int(ver.replace('.',''),16)));offsets.append(off)
    body=b''.join(rows)+b'\0';checksum=2166136261
    for b in body:checksum=((checksum^b)*16777619)&0xffffffff
    return b'vjohook\1'+obj['title_id'].encode()+b'\0'*3+bytes.fromhex(revision)+struct.pack('<I6HI',72+len(body),0,len(rows),0,0,1,0,checksum)+body

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('source',type=Path);p.add_argument('--catalog',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
    if a.source.stat().st_size>32768:raise SystemExit('JSON too large')
    obj=json.loads(a.source.read_text());rev=json.loads(a.catalog.read_text())['revision'];raw=convert(obj,rev)
    if a.out.name!=obj['title_id']+'.vjhook':raise SystemExit('output name must equal Title ID.vjhook')
    with a.out.open('xb') as f:f.write(raw)
    print(f'{a.out.name}: {len(raw)} bytes, restricted declarative profile')
