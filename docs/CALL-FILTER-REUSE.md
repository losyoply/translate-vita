# Rubi CALL Filter 共用（Beta 8 / 01.13 測試版）

## 問題

2026-12-08 實機 PCSG01282（死神と少女）APP_VER 01.02、NID CA5C1B45；固定規則為 01.00/FB4D2C38，Native site 0、CALL imports 4。通用診斷成功擷取 `\\n陽が沈み、夜が来るまでの一瞬の空の色。\\d`，原索引包含唯一不帶控制碼的完整原文，M3 與 PSV 索引 SHA256 均為 6eee02d6467fe3208b1e42310ca215407bffa2eaba1343b81aa16597cd4426da。此前 SCR 專用診斷候選獲使用者初步正常回報；不能視為所有句子或版本均實測通過。

## 通用實作

基準 GitHub main d99ca465eae6457724fac2ab3781cc2c2b0e7039；獨立分支 dev/rubi-call-filters，不含診斷 UI。復用釘選 Rubi c780e8027553e4afc1ec78f5fe33a7e1ac35b9b1 的外部 profile archive 和原文字 Filter interpreter（不重新手寫 117 種規則）。

- 解析既有可信內建 profile，依當前 Title ID 收集已 ported Luna 與 verified site 所附的非空 Filter/encoding pairs，去重。213 profiles、168 款有候選、117 個不同 Filter ID，每款至多 4 pairs；未來超出上限停止 Filter fallback，不截斷候選。未有規則則維持通用處理。
- 先走既有 raw decode/common clean/exact、normalized、layout 查詢；成功即接受。只在 miss 時以原始 bytes 逐一嘗試同 title 的 Filter，保留偵測到的輸入編碼及 Rubi site filter 的語義；CP932 A0 特例保留。無 CALL hookfunc/register/offset 操作，也不導入跨 title 的 Filter。不同 Filter 若命中不同 key，或任一查詢回傳歧義/錯誤，拒絕。保留 CALL exact-only、來源 selector、event consensus 與原本安全檢查；Native site 及 renderer 不變。Filter 是文字變換，非新版 Native 位址驗證；所以可嘗試同 title 舊版本的文字 Filter，不放寬版本/NID/signature 的安裝條件。
- 不需要修改或重建索引。不保證所有 Filter 對 CALL 任意 buffer 都正確或所有遊戲相容；仍需逐步實機驗證來源選擇、台詞時序及效能。閃爍另案，不修改渲染。

## 驗證與產物

- 使用真正的 pinned external profile interpreter 做 213 筆解析、覆蓋量和 SCR 台詞/markup、換行、精確優先、無規則、歧義及衝突測試（ASan/UBSan）；全通過。原 `test_hybrid.sh` 10 組及 `test_hybrid_local.sh` SQLite/CJK 2 組通過。
- VitaSDK 041d18c85aa5 ARM 正常版（無診斷旗標）編譯通過。沿用 verified SQLite 3.54.1、BearSSL 0.6、Unifont 16.0.04。BSS 574048 bytes，較上一版約 +16 bytes；仍需實機效能驗證（含額外查詢及 stack）。原 wchar_t / GNU-stack / locale warnings 保留。
- `VT_RELEASE_RC=1 VT_RELEASE_PRE1=1 VT_RELEASE_PRE2=1 VT_RELEASE_BETA8_FILTERS=1` 建立完整 01.13 VPK。Manager/broker release digest 33ec4bc16143e69819459a316813fc9d7eac1a97440a27d9e453b67ad5cc8948；immutable payload ID 5a9c3719fb23200a。
- 插件 SHA256 a67fa41f53a2c13a028c05a46d5a81dce726296b48fe1d5be410e3c56dbe9cf7；VPK SHA256 72802e8bafc19102399e765ed40a12d197196b4d20e0b7bc27a48af51a3dc904。ZIP CRC、六成員、原 archive digest、plugin/broker bytes、Title ID VTTR00001/APP_VER 01.13 核對通過；兩組 dummy pairing 與 VitaSDK FSELF 逐 byte 一致。生成 desktop-assets 候選放在 build/rubi-call-filters/，不改 main tracked assets。
- 正式 release 尚未發佈，新包尚未安裝。PCSG01282 目前可能使用手動配置的診斷插件；升級前先正常退出遊戲，恢復該 title 正式插件路徑，保留其他設定，不允許兩個翻譯插件同時載入。升級後核對新 config 與實際載入核心，再進遊戲測試；不刪除原翻譯索引。
