"""Synthetic-only integrated/legacy export verification. No real pairing."""
import pathlib
import struct
import sys
import tempfile
import zipfile
import zlib

ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from rc_vpk import write_paired_vpk
from plugin_pairing import SLOT,personalize
from scripts.upgrade_vpk_pre1 import upgrade

def main():
    p=ROOT/'build/integration-pre1'
    pairing=struct.pack('!4s256sH64s65s',b'VTN1',b'test.invalid',18767,b'a'*64,b'\x04'+b'\0'*64)
    admin=struct.pack('!4s256sH64s65s',b'VTN1',b'test.invalid',18767,b'b'*64,b'\x04'+b'\0'*64)
    velf=(p/'plugin/hybrid.velf').read_bytes();plugin=(p/'plugin/psv_translate_hybrid_trial.suprx').read_bytes();template=zlib.compress(velf)
    with tempfile.TemporaryDirectory() as d:
        dest=pathlib.Path(d)/'test.vpk';base=p/'manager/VitaTranslate-Pre1.vpk'
        write_paired_vpk(base,plugin,template,pairing,admin,dest)
        with zipfile.ZipFile(base) as a,zipfile.ZipFile(dest) as b:
            assert len(b.namelist())==8 and b.testzip() is None
            assert b.read('rc/plugin.suprx')==personalize(plugin,template,pairing)
            assert SLOT not in b.read('rc/plugin.suprx') and admin not in b.read('rc/plugin.suprx')
            for name in a.namelist():
                if name!='rc/plugin.suprx':assert a.read(name)==b.read(name)
        old=ROOT/'desktop-assets';write_paired_vpk(old/'VitaTranslate.vpk',(old/'psv_translate_capture_v08.suprx').read_bytes(),(old/'capture-pairing-template.zlib').read_bytes(),pairing,admin,dest)
        with zipfile.ZipFile(dest) as z:assert z.testzip() is None and z.read('payload/psv_translate_capture_v08.suprx').count(pairing)==1
        original=dest.read_bytes();converted=pathlib.Path(d)/'new.vpk';upgrade(dest,p/'desktop-assets',converted)
        assert dest.read_bytes()==original
        with zipfile.ZipFile(converted) as z:assert z.testzip() is None and z.read('rc/plugin.suprx')==personalize(plugin,template,pairing)
        try:upgrade(dest,p/'desktop-assets',converted)
        except ValueError:pass
        else:raise AssertionError('overwrote existing output')
    print('legacy/unified VPK export, synthetic pairing, exact component preservation PASS')

if __name__=='__main__':main()
