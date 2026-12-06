"""User-local upgrade of an existing desktop-exported VPK, stdlib only.
No network, no console secrets, no installation or transfer. The user
explicitly selects the previously exported private VPK and the output folder.
"""
import argparse
import os
from pathlib import Path
import struct
import sys
import tempfile
import zipfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from rc_vpk import write_paired_vpk

def upgrade(previous,assets,output):
    previous,assets,output=Path(previous),Path(assets),Path(output)
    if previous.resolve()==output.resolve() or output.exists():raise ValueError('輸出檔案已存在，請指定新檔名。')
    with zipfile.ZipFile(previous) as z:
        names=z.namelist()
        if len(names)!=len(set(names)) or z.testzip() is not None:raise ValueError('原 VPK 無效。')
        records=[]
        for name in ('vitatranslate-network.bin','vitatranslate-admin.bin'):
            entry='payload/'+name
            if entry not in names or z.getinfo(entry).file_size!=391:raise ValueError('請選擇原桌面 App 匯出的專屬 VPK。')
            data=z.read(entry);magic,host,port,token,point=struct.unpack('!4s256sH64s65s',data)
            if magic!=b'VTN1' or not port or not host.strip(b'\0') or point[0]!=4 or any(c not in b'0123456789abcdef' for c in token):raise ValueError('原 VPK 配對格式無效。')
            records.append(data)
        if records[0][4:262]!=records[1][4:262] or records[0][326:]!=records[1][326:]:raise ValueError('原 VPK 的配對資料不一致。')
    output.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(prefix='.pre1-',dir=output.parent);os.close(fd)
    try:
        write_paired_vpk(assets/'VitaTranslate.vpk',(assets/'psv_translate_capture_v10.suprx').read_bytes(),(assets/'capture-pairing-template.zlib').read_bytes(),records[0],records[1],tmp)
        # Publish without overwriting any original or previously exported VPK.
        os.link(tmp,output)
    finally:
        os.unlink(tmp)
    return output

if __name__=='__main__':
    p=argparse.ArgumentParser(description='以原桌面端專屬 VPK 匯出 Pre1')
    p.add_argument('previous',type=Path)
    p.add_argument('--assets',type=Path,default=ROOT/'build/integration-pre1/desktop-assets')
    p.add_argument('--out',type=Path,default=Path.home()/'Desktop'/'VitaTranslate-Pre1-private.vpk')
    a=p.parse_args()
    try:print('已建立：',upgrade(a.previous,a.assets,a.out))
    except Exception as e:print('未建立 VPK：',type(e).__name__,str(e)[:140],file=sys.stderr);sys.exit(1)
