"""Generate an isolated CJK bitmap asset from pinned GNU Unifont 16.0.04.

Input: upstream unifont_all-16.0.04.hex.gz, GPL-2.0-or-later + font exception.
Do not use private translation data or host proprietary system fonts.
The derived asset is a fixed prototype subset, not a full Unicode font.
"""
import argparse
import gzip
import hashlib
from pathlib import Path

SHA = '20e8b505f602488697979eefc69857f7f6106bceab702f5ac559f4f84e0e7494'
# Common Latin, punctuation, kana, bopomofo, CJK A/unified, compatibility,
# fullwidth forms and replacement. Exclude unassigned/private-use planes.
RANGES = ((0x20, 0x7e), (0xa0, 0x24f), (0x2000, 0x206f),
          (0x2100, 0x22ff), (0x3000, 0x30ff), (0x3100, 0x312f),
          (0x31a0, 0x31bf), (0x3400, 0x4dbf), (0x4e00, 0x9fff),
          (0xf900, 0xfaff), (0xfe10, 0xfe6f), (0xff00, 0xfffd))

def generate(source, output):
    raw=source.read_bytes()
    if hashlib.sha256(raw).hexdigest()!=SHA:
        raise ValueError('Unifont source hash mismatch')
    glyphs={}
    for line in gzip.decompress(raw).decode('ascii').splitlines():
        key,hexdata=line.split(':');cp=int(key,16)
        if not any(a<=cp<=b for a,b in RANGES):continue
        data=bytes.fromhex(hexdata)
        if len(data) not in (16,32) or cp in glyphs:raise ValueError('invalid source glyph')
        glyphs[cp]=data
    # Fixed 33-byte record; byte 0 = width, remaining bytes = 16 big-endian rows.
    # Preserve original pixels, not generated approximations. Zero = absent.
    records=[];ranges=[];missing=0
    for a,b in RANGES:
        ranges.append((a,b,len(records)))
        for cp in range(a,b+1):
            data=glyphs.get(cp)
            if data is None:records.append(bytes(33));missing+=1
            elif len(data)==16:records.append(b'\x08'+b''.join(bytes((v,0)) for v in data))
            else:records.append(b'\x10'+data)
    output.parent.mkdir(parents=True,exist_ok=True)
    with output.open('w',encoding='ascii') as f:
        f.write('/* Derived from GNU Unifont 16.0.04; GPL-2.0-or-later with font exception. See third-party-notices/Unifont.md. */\n')
        f.write('static const struct {uint32_t first,last,index;} vth_ranges[]={\n')
        for a,b,i in ranges:f.write(f'{{0x{a:x},0x{b:x},{i}}},\n')
        f.write('};\nstatic const uint8_t vth_glyphs[][33]={\n')
        for r in records:f.write('{'+','.join(f'0x{b:02x}' for b in r)+'},\n')
        f.write('};\n')
    print(f'Font: {len(records)} slots, {missing} absent, {len(records)*33} bytes, {len(ranges)} ranges')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('source',type=Path);p.add_argument('output',type=Path)
    a=p.parse_args();generate(a.source,a.output)
