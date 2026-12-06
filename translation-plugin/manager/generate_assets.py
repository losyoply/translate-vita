from pathlib import Path
import os
from PIL import Image, ImageDraw, ImageFont

root=Path('build');root.mkdir(exist_ok=True)
fontpath='/System/Library/Fonts/STHeiti Medium.ttc'
labels={
    'st_preview':('整合預覽：點選遊戲管理翻譯包；插件設定唯讀。',21),
    'rc_setup':('首次設定：確認安裝元件與規則庫。',22),
    'rc_restart':('安裝完成，請重新啟動 PSV 一次。',22),
    'rc_ask':('設定 Vita Translate？',30),
    'rc_explain':('自動安裝插件、核心與內建 Hook 規則庫。',21),
    'rc_backup':('保留翻譯包與配對，備份設定；完成後重啟。',21),
    'rc_pair_required':('請由桌面端匯出相同配對的新版 VPK。',22),
    'heading':('Vita Translate',36),'subheading':('遊戲翻譯管理中心  ·  v0.9.6',22),
    'on':('啟用',23),'off':('關閉',23),'rescan':('重新掃描',24),'prev':('上一頁',22),'next':('下一頁',22),
    'apply':('套用設定',24),'cancel':('取消',24),'confirm':('確認套用',24),
    'ask':('套用目前勾選的遊戲？',30),'explain':('只修改翻譯插件的遊戲設定，其他插件不變。',21),
    'backup':('自動備份、儲存並重新載入 taiHEN。',21),
    'api':('API 設定',24),'api_title':('Groq API 設定',34),
    'quota':('最近一次請求的剩餘額度（非即時）',24),
    'daily':('每日剩餘請求',23),'tokens':('每分鐘剩餘 Token',23),
    'edit':('管理 Key',24),'return':('返回',24),'refresh':('更新顯示',24),
    'keyboard':('輸入新的 Groq API Key',30),'tail':('尾碼',22),
    'erase':('退格',24),'save':('儲存新 Key',24),'clear':('清空',24),
    'key_confirm':('確認新增 API Key？',28),
    'shared':('相同組織的 Key 共用額度。',22),
    'output_limit':('另有輸出 Token 上限，此頁無法顯示其即時餘量。',20),
    'enabled_count':('已啟用 / 遊戲總數',21),
    'no_games':('未找到正式 PS Vita 遊戲。',24),
    'st_ready':('點選遊戲切換狀態，再按套用設定。',22),
    'st_pending':('有未儲存的變更，請先套用。',22),
    'st_unavailable':('無法讀取設定檔，未變更任何資料。',22),
    'st_interrupted':('偵測到未完成的設定更新，請先檢查備份。',22),
    'st_unsupported':('設定檔格式不支援，為安全起見停止寫入。',22),
    'st_payload':('安裝檔部署失敗，請檢查空間或備份後重試。',22),
    'st_missing':('找不到 v0.8 翻譯插件。',22),
    'st_changed':('設定檔已變更，請重新掃描。',22),
    'st_render':('無法安全產生新設定，已停止。',22),
    'st_same':('設定沒有變更。',22),
    'st_failed':('儲存失敗，原設定保留。',22),
    'st_recovery':('需手動復原：請保留 .vt-old 備份。',22),
    'st_saved':('已儲存，已重新載入 taiHEN。請重開遊戲。',22),
    'st_reload_failed':('已儲存，重新載入失敗。請手動載入。',22),
    'api_idle':('更新顯示不會消耗 API 請求額度。',22),
    'api_input':('輸入新 Key 後按儲存。',22),
    'api_invalid':('Key 格式錯誤，請檢查字元。',22),
    'api_busy':('正在安全連線至 M4…',22),
    'api_fail':('連線失敗，請確認網路與 M4 服務。',22),
    'api_saved':('新 Key 已儲存，下次翻譯時驗證。',22),
    'api_last':('距上次回應',20),
    'api_seconds':('秒',20),
    'api_http':('回應狀態',20),
    'api_retry':('上次限流等待時間',20),
    'api_unknown':('尚未取得用量，請先進行一次翻譯。',20),
    'api_key':('查看 Key',22),
    'key_len':('字元數',20),
    'pool_title':('API Key 管理',32),'pool_add':('新增 Key',24),
    'pool_use':('查看額度',23),'pool_delete':('刪除',23),
    'pool_current':('查看中',21),'pool_stored':('輪詢中',21),
    'pool_delete_ask':('確定刪除選取的 Key？',28),
    'pool_added':('已新增 Key，原本的使用中 Key 不變。',22),
    'pool_changed':('已切換查看額度的 Key。',22),
    'pool_deleted':('已刪除選取的 Key。',22),
    'pool_full':('最多儲存八組 Key，請先刪除不用的 Key。',22),
    'pool_manual':('固定順序輪詢全部已儲存的 Key。',21),
    'pool_pc':('新增 Key 請在電腦端操作。',21),
}
if os.environ.get('VT_RELEASE_RC')=='1':
    labels.update({'subheading':('遊戲翻譯管理中心  ·  v1.0 RC1',22),'st_ready':('點選遊戲管理；右側切換插件，再套用。',22),'st_missing':('找不到遊戲翻譯插件。',22),'st_payload':('安裝元件驗證失敗，既有資料保留。',22)})
if os.environ.get('VT_RELEASE_PRE1')=='1':
    labels['subheading']=('遊戲翻譯管理中心  ·  v1.0 Pre1',22)
if os.environ.get('VT_RELEASE_PRE2')=='1':
    labels['subheading']=('遊戲翻譯管理中心  ·  v1.0 Pre2',22)
if os.environ.get('VT_RELEASE_PRE3')=='1':
    labels['subheading']=('遊戲翻譯管理中心  ·  v1.0 Pre3',22)
out=['#ifndef VT_MANAGER_LABELS','#define VT_MANAGER_LABELS','#include <stdint.h>',
     'typedef struct {unsigned w,h;const uint8_t *bits;} Label;']
for name,(s,size) in labels.items():
    f=ImageFont.truetype(fontpath,size,index=0);b=f.getbbox(s);w=(max(1,b[2]-b[0])+7)//8*8;h=max(1,b[3]-b[1])
    im=Image.new('1',(w,h));ImageDraw.Draw(im).text((-b[0],-b[1]),s,font=f,fill=1)
    out.append('static const uint8_t ml_'+name+'_data[]={'+','.join(map(str,im.tobytes()))+'};')
    out.append('static const Label ml_'+name+'={'+str(w)+','+str(h)+',ml_'+name+'_data};')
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
d=ImageDraw.Draw(im);d.rounded_rectangle((9,9,119,119),radius=27,fill='#267cb1')
d.rounded_rectangle((21,22,107,93),radius=14,fill='#edf7fc')
d.polygon([(43,86),(43,108),(65,86)],fill='#edf7fc')
f=ImageFont.truetype(fontpath,56,index=0);b=f.getbbox('譯')
d.text(((128-(b[2]-b[0]))/2-b[0],25-b[1]),'譯',font=f,fill='#18527b')
im.quantize(colors=64).save(root/'icon0.png')
