from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import os

root=Path('build');root.mkdir(exist_ok=True)
fontpath='/System/Library/Fonts/STHeiti Medium.ttc'
labels={
    'back':('返回',24),'my_games':('我的遊戲',25),'game_manage':('遊戲管理',25),
    'pack_list':('已匯入的翻譯包',25),'add_pack':('新增翻譯包',25),'sub_settings':('字幕設定',25),
    'pack_empty':('尚無已匯入的翻譯包',22),'pack_ready':('已選用（遊戲翻譯尚未啟用）',20),
    'pack_unselected':('尚未選用翻譯包',22),'pack_use':('選用翻譯包',24),'pack_saved':('已保存選擇',22),
    'pack_error':('無法讀取或保存選擇，請重試',21),'pack_bad':('略過無效的資料庫',20),
    'game_hint':('選擇遊戲，管理其離線翻譯',20),'manage_hint':('選擇功能；返回可更換遊戲',20),
    'pack_hint':('選用已匯入的翻譯包，不需重新建立索引',20),
    'source_hint':('為目前遊戲新增翻譯包，原檔不會改動',20),
    'game_open':('進入遊戲管理',24),'open':('開啟',24),'refresh':('重新整理',24),
    'rows_short':('筆',20),'pack_count':('份已匯入',20),
    'return':('離開',24),'prev':('上一頁',22),'next':('下一頁',22),'no_games':('未找到正式 PS Vita 遊戲。',24),
    'offline':('離線預翻譯',24),'of_heading':('Vita Translate Offline',34),
    'of_home':('總覽',23),'of_games':('遊戲',23),'of_packs':('預翻譯',23),'of_subtitle':('字幕',23),
    'of_preview':('匯入測試版・尚未啟用遊戲翻譯',20),
    'of_desktop':('桌面翻譯',22),'of_hook':('Text Hook',22),
    'of_game':('選擇遊戲',24),'of_pack':('選擇翻譯檔',24),'of_none':('尚未選擇',22),
    'of_hook_ok':('已驗證擷取（1.01）',21),'of_hook_unknown':('Hook 相容性待驗證',21),
    'of_hook_candidate':('Rubi 有規則・待實機驗證',21),'of_hook_absent':('尚無可用的上游規則',21),
    'hook_manage':('Hook 規則管理',25),'hook_catalog_install':('安裝內建規則庫',24),'hook_custom_import':('匯入自訂 Hook 規則',24),
    'hook_custom_disable':('停用自訂規則・使用內建',24),'hook_builtin':('內建規則庫',21),'hook_custom':('自訂規則',21),
    'hook_valid':('已保存',21),'hook_invalid':('無效或版本不同',21),'hook_absent':('尚未安裝',21),
    'hook_rule_saved':('規則已保存；待重開遊戲安全驗證',20),'hook_rule_failed':('失敗：檔案、格式或既有備份衝突',20),
    'hook_rule_hint':('規則不是翻譯包；須通過遊戲版本及指令驗證',20),'hook_rule_confirm':('確認規則操作？',28),
    'hook_rule_keep':('保留原始檔及舊規則備份，不修改 taiHEN',20),'hook_rule_restart':('設定於下次遊戲啟動時生效',21),
    'policy_title':('本機翻譯設定',25),'policy_off':('完全停用 Hook',24),'policy_auto':('自動翻譯',24),'policy_manual':('手動翻譯',24),'policy_pause':('暫停查詢',24),
    'policy_fuzzy':('模糊匹配',24),'policy_yes':('開',24),'policy_no':('關',24),'policy_hint':('模糊需新版索引，可能誤配；設定於重開遊戲生效',20),'policy_saved':('已保存此遊戲設定',21),'policy_bad':('無法保存設定；原資料保留',21),'policy_save':('保存設定',24),
    'of_choose':('選擇',24),'of_selected':('已選取',22),
    'of_dir_missing':('找不到匯入資料夾',22),'of_dir_error':('無法掃描資料夾',22),
    'of_no_files':('未找到 JSON 或 SQLite 檔案',22),'of_scan_limit':('檔案數量或名稱超出顯示限制',20),
    'of_scan':('掃描檔案',24),'of_import_wait':('選擇遊戲及來源檔，確認後建立本機索引',21),
    'of_bind_wait':('遊戲與檔案選擇為草稿，未修改 taiHEN',21),
    'of_source':('來源檔案（保留原檔）',22),'of_ready':('尚未啟用離線翻譯',22),
    'of_auto':('自動',24),'of_manual':('手動',24),'of_pause':('暫停',24),
    'of_trigger':('字幕觸發方式',24),'of_size':('字體大小',24),'of_sample':('中文字幕預覽',24),
    'of_sub_wait':('字幕設定為草稿，實際渲染尚未接入',21),
    'of_nav':('L / R 切換頁面；方向鍵選擇；觸控亦可',19),
    'of_change':('切換觸發',23),'of_go_games':('選擇遊戲',23),
    'of_minus':('縮小',22),'of_plus':('放大',22),
    'of_home_note':('先選遊戲、來源檔，再建立本機索引。',22),
    'of_exit_preview':('預覽版不修改插件設定',20),
    'of_import':('匯入索引',24),'of_confirm_import':('確認匯入並綁定遊戲',28),
    'of_cancel':('取消',24),'of_confirm':('確認匯入',24),'of_close':('關閉',24),
    'of_need_game':('請先選擇要綁定的遊戲',22),'of_work':('正在建立本機索引',28),
    'of_rows':('已處理筆數',22),'of_commit':('正在儲存及驗證，請勿關閉',26),
    'of_success':('索引匯入成功',28),'of_fail':('匯入失敗，未啟用遊戲翻譯',26),
    'of_cancelled':('已取消匯入',28),'of_cancel_pending':('正在取消，請勿關閉',22),
    'of_keep':('原始預翻譯檔案保留不變',22),'of_not_active':('索引已保存；遊戲啟用功能尚未接入',21),
    'of_format':('目前支援平面 JSON 與 Luna rengong SQLite',20),
    'of_storage':('請確認資料格式、儲存空間或錯誤碼',20),
    'of_bind':('綁定遊戲',22),'of_file':('來源檔',22),
}
for size in range(16,37,2):
    labels[f'of_sample_{size}']=('中文字幕預覽',size)
if os.environ.get('VOU_INTEGRATED')=='1':
    labels.update({'of_heading':('Vita Translate',34),'of_preview':('本機翻譯包管理',20),'pack_ready':('已選用翻譯包',20),'of_not_active':('索引已保存；請選用翻譯包',21),'of_fail':('匯入失敗，原有翻譯包保留',26)})
out=['#ifndef VT_MANAGER_LABELS','#define VT_MANAGER_LABELS','#include <stdint.h>',
     'typedef struct {unsigned w,h;const uint8_t *bits;} Label;']
for name,(s,size) in labels.items():
    f=ImageFont.truetype(fontpath,size,index=0);b=f.getbbox(s);w=(max(1,b[2]-b[0])+7)//8*8;h=max(1,b[3]-b[1])
    im=Image.new('1',(w,h));ImageDraw.Draw(im).text((-b[0],-b[1]),s,font=f,fill=1)
    out.append('static const uint8_t ml_'+name+'_data[]={'+','.join(map(str,im.tobytes()))+'};')
    out.append('static const Label ml_'+name+'={'+str(w)+','+str(h)+',ml_'+name+'_data};')
out.append('static const Label *const ml_of_samples[]={'+','.join('&ml_of_sample_'+str(s) for s in range(16,37,2))+'};')
# Clear, consistently aligned ASCII digits, identifiers and keyboard letters.
ascii_font=ImageFont.truetype('/System/Library/Fonts/Menlo.ttc',19,index=0)
for c in range(32,127):
    im=Image.new('1',(16,24));d=ImageDraw.Draw(im)
    d.text((1,1),chr(c),font=ascii_font,fill=1,anchor='lt')
    out.append('static const uint8_t ml_ascii_'+str(c)+'[]={'+','.join(map(str,im.tobytes()))+'};')
out.append('static const Label ml_ascii[]={'+','.join('{16,24,ml_ascii_'+str(c)+'}' for c in range(32,127))+'};')
out.append('#endif')
(root/'manager_labels.h').write_text('\n'.join(out)+'\n')
im=Image.new('RGB',(128,128),'#172331')
d=ImageDraw.Draw(im);d.rounded_rectangle((9,9,119,119),radius=27,fill='#287c68')
d.rounded_rectangle((21,22,107,93),radius=14,fill='#edf7fc')
d.polygon([(43,86),(43,108),(65,86)],fill='#edf7fc')
f=ImageFont.truetype(fontpath,56,index=0);b=f.getbbox('離')
d.text(((128-(b[2]-b[0]))/2-b[0],25-b[1]),'離',font=f,fill='#165b48')
im.quantize(colors=64).save(root/'icon0.png')
