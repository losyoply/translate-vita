from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

root=Path('build');root.mkdir(exist_ok=True)
fontpath='/System/Library/Fonts/STHeiti Medium.ttc'
labels={
    'return':('離開',24),'prev':('上一頁',22),'next':('下一頁',22),'no_games':('未找到正式 PS Vita 遊戲。',24),
    'offline':('離線預翻譯',24),'of_heading':('Vita Translate Offline',34),
    'of_home':('總覽',23),'of_games':('遊戲',23),'of_packs':('預翻譯',23),'of_subtitle':('字幕',23),
    'of_preview':('介面測試版・設定尚未套用至遊戲',20),
    'of_desktop':('桌面翻譯',22),'of_hook':('Text Hook',22),
    'of_game':('選擇遊戲',24),'of_pack':('選擇翻譯檔',24),'of_none':('尚未選擇',22),
    'of_hook_ok':('已驗證擷取（1.01）',21),'of_hook_unknown':('Hook 相容性待驗證',21),
    'of_choose':('選擇',24),'of_selected':('已選取',22),
    'of_dir_missing':('找不到匯入資料夾',22),'of_dir_error':('無法掃描資料夾',22),
    'of_no_files':('未找到 JSON 或 SQLite 檔案',22),'of_scan_limit':('檔案數量或名稱超出顯示限制',20),
    'of_scan':('掃描檔案',24),'of_import_wait':('索引匯入尚未接入；目前僅選擇來源檔',21),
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
}
for size in range(16,37,2):
    labels[f'of_sample_{size}']=('中文字幕預覽',size)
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
