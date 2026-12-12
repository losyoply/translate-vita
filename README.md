# VitaTranslate

在 PS Vita 遊戲內顯示翻譯字幕，支援兩種翻譯方式。

[下載最新版](https://github.com/losyoply/translate-vita/releases)

| | AI 即時翻譯 | 離線預翻譯 |
| --- | --- | --- |
| 電腦 | 遊玩時需開啟 | 遊玩時可關機 |
| 網路、API Key | 需要 | 不需要 |
| 翻譯包 | 不需要 | 需要 |
| 翻譯方式 | AI 截圖翻譯 | Text Hook 自動翻譯 |

兩種模式可以共存。需要已破解的 PSV。

> 使用AI翻譯時電腦必須保持開機不休眠且不關閉應用。

macOS： 在終端機（Terminal）執行 caffeinate -ims，可防止電腦休眠。

Windows： 在終端機（Terminal）執行 powercfg /change standby-timeout-ac 0，可防止電腦在接上電源時自動休眠。

## 2. 下載電腦端程式

可直接在 [Releases](https://github.com/losyoply/translate-vita/releases)，下載對應版本：

| 電腦 | 下載檔案 |
| --- | --- |
| Windows x64 | `VitaTranslate-Windows-x64.zip` |
| macOS Apple Silicon | `VitaTranslate-macOS-arm64.zip` |

1. 下載並解壓縮 ZIP。開啟 `VitaTranslate.exe`或`VitaTranslate.app`


## 3. 設定 API Key 或 LunaTranslator 翻譯後端 與 設定連線 (使用預翻譯可跳過)

**才知道groq鎖國區...可用自訂api**

- **Groq**：groq每個帳號有免費額度，可以多搞幾個帳號的api新增。會自動輪流使用儲存的api，避免達到分鐘和每日限額
- **自訂 API**：若無法使用 Groq，可填入其他支援圖片輸入的 OpenAI-compatible API 的 Base URL（例如 `https://example.com/v1`）、完整 Model ID 與 API Key，再按「儲存並使用自訂 API」。
- **LunaTranslator 翻譯後端**：如果平常有使用 [LunaTranslator](https://github.com/HIllya51/LunaTranslator)，可以直接使用它的 OCR 及翻譯功能。使用時需保持 VitaTranslate 和 LunaTranslator 同時運行。OCR、翻譯模型、API Key 及 Prompt 均在 LunaTranslator 內設定，不需要在 VitaTranslate 重複設定。
    1. 開啟 LunaTranslator，設定好 OCR、翻譯器及目標語言。
    2. 在 LunaTranslator 的「設定 → 網路服務」中啟用網路服務（預設 Port：2333）。
    3. 在 VitaTranslate 電腦端的 API 管理頁面，點選「LunaTranslator 設定」。
    4. 服務位址填入 `http://127.0.0.1:2333`（若在其他電腦執行，則填入對應的 IP 及 Port）。
    5. 翻譯器 ID 可留空，或指定想使用的翻譯器。可透過瀏覽器開啟 `http://127.0.0.1:2333/api/list/translator` 查詢 ID。
    6. 點選「儲存並使用 LunaTranslator」，再依下方步驟完成 PSV 連線設定。

感謝 [@kkk33FF](https://github.com/kkk33FF) 提供此功能（[PR #1](https://github.com/losyoply/translate-vita/pull/1)）！


> 自訂 API 的金鑰與 Groq 分開儲存，可隨時切換回 Groq。自訂 API 不提供 Groq 額度統計及多 Key 輪替，模型與費用以你選擇的服務為準。截圖會傳送至所選的服務。

> 自訂 API可勾「使用 PSV 推理等級」：reasoning_effort 參數會隨 PSV插件上設置的 none/low/medium/high 變化，並覆蓋 JSON 內同名欄位，其餘參數維持原值。預設不勾選，避免不支援此參數的模型報錯。

![截圖_2026-11-28_中午12.02.50](docs/screenshots/readme/01-api.jpg)


### 設定連線（二選一）
**連線方式或是ip有改變的話，psv安裝的vdk也要更新！**

### A. 同一 Wi-Fi

1. 電腦與 PSV 連上同一個 Wi-Fi。
2. 電腦 IPv4：按「自動偵測」。
3. PSV IPv4：在 VitaShell 按 SELECT 開啟 FTP，可看到 IP。
4. 「儲存連線設定」。
5. 「啟動並測試連線」。

### B. 遠端連線

只需要在電腦安裝 Tailscale，PSV 不需要。

1. [下載 Tailscale](https://tailscale.com/download)，安裝並登入。
2. 回到 VitaTranslate，「偵測登入」。
3. 「儲存連線設定」。
4. 「① 啟用遠端通道」。
5. 若要求批准，「② 開啟批准頁面」，完成批准後再啟用一次。
6. 「③ 測試連線」。


## 5. 安裝到 PSV

將 `VitaTranslate.vpk` 傳到 PSV 安裝。
開啟 **VitaTranslate Manager**。啟用想翻譯的遊戲。
按「套用設定」。
重開遊戲。
![02-manager](docs/screenshots/readme/02-manager.webp)

### 翻譯包
https://www.flamecho.top/p/trans
使用了這位老師的預翻譯檔案測試><我只測試了sqlite檔案，json還沒有試過不知道能不能正常跑
- 把sqlite檔案直接放在ux0:data/VitaTranslateOffline/import 的話，可以在插件里面按新增翻译包（他会自动建立索引到ux0:data/VitaTranslateOffline/index里面） 但用psv建立會很慢，建议用电脑工作台建立索引後直接放到 ux0:data/VitaTranslateOffline/index。里面正确有东西的话应该会看到已匯入的翻译包n个（？）
<img width="1061" height="574" alt="截圖 2026-12-13 凌晨3 53 51" src="https://github.com/user-attachments/assets/ed3ba2a3-29e8-440b-92b8-d27f168caf2d" />

<img width="960" height="544" alt="2026-12-07-041029" src="https://github.com/user-attachments/assets/9d458e1e-7462-4fc1-bf07-3bd4a9113b1b" />
<img width="960" height="544" alt="IMG_4537" src="https://github.com/user-attachments/assets/a3d6b2ad-f6c5-46e8-a11b-3f63fb5c9381" />
#### 記得要按”選用翻譯包“


少數遊戲匹配不到翻譯的情況設定可以調低模糊匹配（本地翻譯會顯示未收錄）。翻譯速度會下降。
<img width="300" height="270" alt="179662844800-774" src="https://github.com/user-attachments/assets/5a61b982-d1f6-4f41-b8c1-06bd0e2dbaf0" />


## 6. 翻譯

遊戲內按「譯」。字幕會直接出現在畫面上。


### 遊戲內操作

| 操作 | 功能 |
| --- | --- |
| 點「譯」 | 擷取畫面並翻譯 |
| 翻譯中再點「譯」 | 取消翻譯 |
| 長按「譯」可拖曳 | 移動按鈕 |
| 點齒輪 | 開啟翻譯設定 |
| 長按字幕框頂部可拖拽 | 移動字幕框 |
| 長按字幕框右下角可調整大小 | 調整字幕框大小 |
| 點字幕框 | 切換字幕頁面（多頁時） |
| 點字幕右上角 × | 關閉字幕 |

### 框選翻譯區域
一開始默認全圖翻譯。
自己框選後會保存位置，之後都擷取同一個位置
![05-psv-screen](docs/screenshots/readme/03-region.png)
![06-psv-screen](docs/screenshots/readme/04-translation.png)

## 7. 之後使用

**不需重新安裝 VPK。**
若連線主機的網域ip等...未改變，不需重新下載vpk。


電腦可以熄屏，App 可以最小化，不能讓電腦休眠。

## 其他
mac擋的話隱私權欲安全性可以強制打開
![截圖 2026-11-28 清晨5.09.25](docs/screenshots/readme/05-macos-security.png)
![截圖 2026-11-28 清晨5.09.52](docs/screenshots/readme/06-macos-security.png)

## Contributors / 貢獻者

- [@kkk33FF](https://github.com/kkk33FF) — LunaTranslator 翻譯後端、本地 OCR 基礎支援、翻譯效能及 Windows 相容性改善（[PR #1](https://github.com/losyoply/translate-vita/pull/1)）。

感謝所有幫忙完善、測試及回報問題的使用者！
