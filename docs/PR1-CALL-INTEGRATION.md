# PR #1 與 CALL 回歸整合（2026-12-08）

## 基準與保留範圍

- GitHub main 基準：`35d693b0ddba25d70d20e76f20e131f9b13923f5`（PR #1 merge），舊基準 `948d86c3c46fd0134156ff43e7661f38579ad8df`。本機獨立分支 `integration/pr1-call-regression`；原工作樹保留，不推送。
- 已實機通過的 Collar × Malice 測試插件 SHA256 `1ea3c326d14f9dc53595e477298a57c07ea3e2ffd8e97aadbfcd336aafdc4fbd`；原工作樹 `build/collar-dual-single-trial/` 保留二進位、tracked patch 與 untracked archive，可回復原狀。
- PR 原始版本移除 `local_poll_line` 內的 CALL 分派及 CALL 的 exact-only 保護；native-site poll 在 CALL 模式會直接回傳 0。恢復分派與保護，不回退 PR。
- 將經測試的 64 筆非阻塞事件佇列、雙來源共識與三筆跨時間單來源驗證移入通用引擎。事件模式暫限已測 PCSG00866 01.02/NID 2F76AA3C；其他 CALL 遊戲保留既有 stream selector，固定位置 Hook 仍走原本驗證流程。此限制不是固定 caller 位址規則；其他版本不會因此被拒絕 Hook。新增身分閘門測試。待跨遊戲實機驗證後才擴大 rollout。
- 查詢保留 exact 優先，僅在 miss 後清理已觀察的 `#Color[10]`、`#Color[7]`、`#n` 與 CJK 排版空白；不重建索引、不修改儲存譯文。未知及轉義標籤保留。排除所有唯讀指令與文字歷史診斷 UI。
- PR 的 LunaTranslator 後端、Windows 編譯、本地 OCR、截圖自動觸發及已存在工作長輪詢保留。OCR/自動截圖仍不在正常 hybrid build 啟用。AI 手動政策不變。管理 App 舊檔安全回收修正仍留在原工作樹，須獨立整合、驗證後才能發佈。

## 可重現的驗證

- 原始 PR：9 個 C host 測試程式通過；36 項 Python（Luna、receiver、gateway）通過；使用與原試驗一致的釘選 Rubi、VitaSDK、BearSSL、SQLite、catalog 與 broker stubs，hybrid 交叉編譯通過。原始插件 SHA256 `93e20f3f0774dd08b0967913cb0d56d6c96cd2676b09879dfa124ae2eef3ea48`。
- 整合後：13 個不同的 C host 測試程式通過（ASan/UBSan；包含 CALL event、stream selector、matching、local bitmap、既有 hybrid tests）。交叉編譯通過，插件 `build/pr1-integrated/psv_translate_hybrid_trial.suprx` SHA256 `d27e5cb623f919b01fa3233f6865808ceab9ecc48a32734250fb50c365133b79`。原有 wchar_t/GNU-stack/locale warnings 仍在。BSS 由 474304 增至 574032 bytes；實機記憶體/效能仍待驗證。
- 擴大 Python 回歸初次 62 pass/1 fail：原 PR 的 2.5s long poll 對不存在的 job 也等待，舊 panel test 的 2s socket timeout 可重現；receiver/panel test 在 CALL 修改之前後一致。獨立修正：不存在或已清除的 job 立即回傳 pending；已存在的 job 保留長輪詢。新增 known-pending 到 ready、到期 pending 驗證。再跑 63 pass/0 fail。未以放寬測試 timeout 掩蓋問題。
- 測試：`bash translation-plugin/native-capture/test_hybrid.sh`（已加入 event test），另以 pinned Rubi `hook_stream.c` 編譯 `test_hybrid_call_select.c`；使用 SQLite 編譯 `offline-db/test_match.c`、`native-capture/test_hybrid_local.c`；詳細 log 位於 `build/pr1-baseline/` 與 `build/pr1-integrated/`。
- 未對 PSV 部署、未建立完整 VPK、未實機驗證此整合版、未測 Windows 安裝包或 OCR model/自動截圖實機；不推送、不修改 README。發佈阻擋：Save 1 / Save 2（含紅色用語）、其他固定/CALL 遊戲、手動 AI、Luna 後端及整合 VPK 覆蓋升級測試。保留現行實機成功版供回退。
