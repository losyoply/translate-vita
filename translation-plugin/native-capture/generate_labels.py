"""Generate small UI label bitmaps; the system font never leaves the Mac."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
labels={
    'hook_settings':('本機翻譯',22),'hook_translate':('翻譯目前畫面',22),'hook_ready':('可用',15),
    'hook_auto_on':('自動：開',22),'hook_auto_off':('自動：關',22),
    'fuzzy':('模糊匹配',22),'fuzzy_off':('關',22),'percent':('%',20),
    'hook_disabled':('Hook 已停用',15),'hook_paused':('已暫停',15),
    'prefs_saved':('設定已保存至 PSV',17),'prefs_pending':('正在保存設定',17),'prefs_failed':('設定未保存・請重試',17),
    'hook':('本機',24),'hook_auto':('自動',18),'hook_manual':('手動',18),'hook_pause':('暫停',18),
    'hook_miss':('未收錄',18),'hook_fail':('不可用',18),'hook_wait':('待台詞',18),
    'hook_mem':('記憶體',18),'hook_core':('核心未連',15),'hook_pack':('無翻譯包',15),
    'hook_db':('資料庫',18),'hook_site':('Hook不符',14),'hook_query':('查詢錯誤',14),
    'hook_diag':('本機錯誤碼：',15),'region_use':('使用框選',22),'region_edit':('重新框選',22),
    **{f'hex{i:x}':(f'{i:X}',15) for i in range(16)},
    'translate':('譯',36),'gear':('⚙',26),'settings':('翻譯設定',30),'region':('框選翻譯區域',24),
    'full':('全畫面',24),'font':('文字大小',24),
    'theme':('字幕配色',24),'dark':('深色',24),'light':('淺色',24),'reset':('恢復字幕預設',24),
    'close':('完成',24),'hint':('拖曳字幕頂部移動，右下角調整大小',19),
    'select':('拖曳框選文字區域；點齒輪取消',22),'cancel':('取消',20),
    'working':('…',30),'error':('!',32),
    'input':('翻譯方式',23),'image':('AI 看圖',23),
    'effort':('思考程度',23),'none':('關閉',22),'low':('低',22),'medium':('中',22),'high':('高',22),
    'reset_short':('恢復字幕預設',20),
}
import os
def _label_font():
    override=os.environ.get('VTC_LABEL_FONT')
    if override:return override
    if os.name=='nt':
        fonts=Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'
        for name in ('msjh.ttc','msjhbd.ttc','msyh.ttc','msmingliu.ttc','simsun.ttc','segoeui.ttf'):
            if (fonts/name).is_file():return str(fonts/name)
        return str(fonts/'msjh.ttc')
    return '/System/Library/Fonts/STHeiti Medium.ttc'
fontpath=_label_font()
out=['#ifndef VTC_LABELS_H','#define VTC_LABELS_H','#include <stdint.h>','typedef struct {unsigned w,h;const uint8_t *bits;} VtcLabel;']
for name,(s,size) in labels.items():
    f=ImageFont.truetype(fontpath,size,index=0)
    b=f.getbbox(s);w=(max(1,b[2]-b[0])+7)//8*8;h=max(1,b[3]-b[1])
    im=Image.new('1',(w,h));ImageDraw.Draw(im).text((-b[0],-b[1]),s,font=f,fill=1)
    out.append('static const uint8_t label_'+name+'_data[]={'+','.join(map(str,im.tobytes()))+'};')
    out.append('static const VtcLabel label_'+name+'={'+str(w)+','+str(h)+',label_'+name+'_data};')
out.append('#endif')
Path('build').mkdir(exist_ok=True)
Path('build/ui_labels.h').write_text('\n'.join(out)+'\n')
