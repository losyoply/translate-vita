"""Package a user-initiated desktop export using existing pairing data.
Pure packaging function; no filesystem discovery or account/credential reads.
Both legacy and unified VPKs use the same existing personalization contract.
"""
import zipfile
from plugin_pairing import personalize

def write_paired_vpk(base, plugin, template, pairing, admin, output):
    payload={'payload/vitatranslate-network.bin':pairing,
             'payload/vitatranslate-admin.bin':admin}
    with zipfile.ZipFile(base) as source:
        names=source.namelist()
        if len(names)!=len(set(names)) or any(n.startswith('payload/') for n in names):
            raise ValueError('通用 VPK 不可包含私人配對資料或重複項目。')
        integrated='rc/plugin.suprx' in names
        member='rc/plugin.suprx' if integrated else 'payload/psv_translate_capture_v08.suprx'
        if integrated and not {'rc/broker.skprx','hooks/profiles.vjhp','eboot.bin','sce_sys/param.sfo'}<=set(names):
            raise ValueError('整合版安裝元件不完整。')
        if integrated and source.read(member)!=plugin:
            raise ValueError('VPK 與插件模板版本不一致。')
        payload[member]=personalize(plugin,template,pairing)
        with zipfile.ZipFile(output,'w',compression=zipfile.ZIP_DEFLATED) as target:
            for info in source.infolist():
                if integrated and info.filename==member:
                    target.writestr(info,payload[member]);continue
                target.writestr(info,source.read(info))
            for name,data in payload.items():
                if not integrated or name!=member:target.writestr(name,data)
    with zipfile.ZipFile(output) as result:
        if result.testzip() is not None or any(result.read(n)!=b for n,b in payload.items()) or result.read(member).count(pairing)!=1:
            raise ValueError('VPK 驗證失敗。')
