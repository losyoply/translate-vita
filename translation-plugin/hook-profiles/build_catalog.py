#!/usr/bin/env python3
"""Generate the exact pinned Rubi archive and a small title/hash manifest.
Never fetch a moving branch or hand-maintain game lists. Generated output is
build material; the input is an explicit upstream checkout/export.
"""
import argparse
import hashlib
import json
import struct
import subprocess
from pathlib import Path

PIN = 'c780e8027553e4afc1ec78f5fe33a7e1ac35b9b1'
PIN_ARCHIVE = '06350acefae55f84db7d6376ddd8e2845be44445a35fcaab5cd7fa92850b3ee6'

def records(data):
    if len(data) < 16 or data[:8] != b'vjohkdb1':
        raise ValueError('archive magic')
    count, reserved = struct.unpack_from('<II', data, 8)
    if reserved or not 0 < count <= 4096 or 16 + count * 20 > len(data):
        raise ValueError('archive header')
    last = b''
    end = 16 + count * 20
    revision = None
    for i in range(count):
        title, off, n = struct.unpack_from('<12sII', data, 16 + 20*i)
        key = title[:9]
        if title[9:] != b'\0'*3 or not all(48 <= c <= 57 or 65 <= c <= 90 for c in key) or key <= last:
            raise ValueError('invalid or unsorted title')
        if off != end or not 72 <= n <= 1024 or off+n > len(data):
            raise ValueError('profile bounds')
        blob = data[off:off+n]
        if blob[:8] != b'vjohook\1' or blob[8:20] != title or struct.unpack_from('<I',blob,52)[0] != n:
            raise ValueError('profile identity')
        if revision is None: revision = blob[20:52]
        if blob[20:52] != revision: raise ValueError('mixed revisions')
        h = 2166136261
        for b in blob[72:]: h = ((h ^ b)*16777619) & 0xffffffff
        if h != struct.unpack_from('<I',blob,68)[0]: raise ValueError('profile checksum')
        nl,nv,nf,no,ns=struct.unpack_from('<5H',blob,56)
        if nl>16 or nv>8 or 72+18*nl+36*nv+4*nf+8*no+ns!=n: raise ValueError('record bounds')
        ported=sum(blob[72+18*j+13]==1 for j in range(nl))
        yield dict(title=key.decode(),offset=off,bytes=n,luna=nl,ported=ported,verified=nv,sha256=hashlib.sha256(blob).hexdigest(),revision=revision.hex())
        last=key;end=off+n
    if end!=len(data): raise ValueError('trailing archive data')

def emit(archive, out):
    data=archive.read_bytes(); rows=list(records(data)); out.mkdir(parents=True,exist_ok=True)
    if hashlib.sha256(data).hexdigest()!=PIN_ARCHIVE:raise ValueError('pinned exporter/archive mismatch; update pin after upstream review')
    manifest=dict(upstream_commit=PIN,sha256=hashlib.sha256(data).hexdigest(),bytes=len(data),revision=rows[0]['revision'],titles=rows)
    (out/'catalog.json').write_text(json.dumps(manifest,indent=2)+'\n')
    digest=','.join('0x'+manifest['sha256'][i:i+2] for i in range(0,64,2))
    lines=['/* Generated from pinned Rubi archive; do not edit. */','#ifndef VT_HOOK_CATALOG_H','#define VT_HOOK_CATALOG_H','#include <string.h>',f'#define VT_HOOK_REVISION "{manifest["revision"]}"',f'#define VT_HOOK_ARCHIVE_BYTES {len(data)}u',f'static const unsigned char vt_hook_archive_sha256[32]={{{digest}}};', 'typedef struct {char title[10]; unsigned char ported,verified; unsigned char sha256[32];} VtHookEntry;', 'static const VtHookEntry vt_hook_entries[]={']
    for r in rows:
        digest=','.join('0x'+r['sha256'][i:i+2] for i in range(0,64,2))
        lines.append(f'{{"{r["title"]}",{r["ported"]},{r["verified"]},{{{digest}}}}},')
    extra=[r['title'] for r in rows if r['verified'] and not r['title'].startswith(('PCS','VLJ','NPXS','VTTR','VTUI'))]
    lines.extend(['};','static inline const VtHookEntry *vt_hook_find(const char *title){','    if(!title||strlen(title)!=9)return 0;','    unsigned lo=0,hi=sizeof(vt_hook_entries)/sizeof(vt_hook_entries[0]);','    while(lo<hi){unsigned mid=lo+(hi-lo)/2;int cmp=strcmp(title,vt_hook_entries[mid].title);if(!cmp)return &vt_hook_entries[mid];if(cmp<0)hi=mid;else lo=mid+1;}return 0;','}', 'static inline int vt_hook_extra_title(const char *s){return s&&('+('||'.join('!strcmp(s,"'+t+'")' for t in extra) or '0')+');}', '#endif'])
    (out/'hook_catalog.h').write_text('\n'.join(lines)+'\n')
    print(f'{len(rows)} profiles; {sum(bool(r["ported"] or r["verified"]) for r in rows)} candidate titles; {sum(r["ported"] for r in rows)} ported Luna sites; {sum(r["verified"] for r in rows)} verified entries; {len(data)} bytes; SHA256 {manifest["sha256"]}')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rubi',type=Path,required=True);p.add_argument('--out',type=Path,required=True);args=p.parse_args()
    # Use the actual exporter from the specified pinned source. The source
    # export's revision is embedded in every record and checked by the C parser.
    args.out.mkdir(parents=True,exist_ok=True)
    archive=args.out/'profiles.vjhp'
    subprocess.run(['python3',str(args.rubi/'tools/hook_profiles.py'),'--output',str(archive)],check=True)
    emit(archive,args.out)
