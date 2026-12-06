"""User-run export helper for the private Pre1 acceptance build.
Use the same desktop configuration as the existing application. No new
credentials are generated, no secrets are printed, and nothing is uploaded.
"""
import argparse
import os
from pathlib import Path
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))

def main():
    p=argparse.ArgumentParser(description='匯出 Vita Translate Pre1 專屬 VPK（沿用原配對）')
    p.add_argument('--assets',type=Path,default=ROOT/'build/integration-pre1/desktop-assets')
    p.add_argument('--out',type=Path,default=Path.home()/'Desktop'/'VitaTranslate-Pre1')
    a=p.parse_args()
    managed=False
    if sys.platform=='darwin' and 'VITATRANSLATE_DATA' not in os.environ:
        existing=Path.home()/'PSV-Dev-Service'
        agents=Path.home()/'Library/LaunchAgents'
        managed=(existing/'.private'/'translation.json').is_file() and all((agents/(name+'.plist')).is_file() for name in ('local.psv.translation','local.psv.tls-gateway'))
        if managed:os.environ['VITATRANSLATE_DATA']=str(existing)
    import desktop_core
    cfg=desktop_core.BackgroundServices().config() if managed else None
    dest=desktop_core.export_files(a.out,cfg=cfg,existing_only=True,assets=a.assets)
    print('已匯出：',dest/'VitaTranslate.vpk')

if __name__=='__main__':main()
