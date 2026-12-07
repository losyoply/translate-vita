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

## 完整 VPK 打包（2026-12-08）

- 本機 commit `a62fd832e37986e5e1be6535fddf624bd5eb475a` 整合舊核心安全清理，保留所有未引用確認、active config priority、兩份 config 重新讀取、SCE magic、一般檔案與刪除結果檢查。七個 manager host tests 經 ASan/UBSan 通過；舊 trial/preview 測試須使用對應 compile flags（VTC_INTEGRATED_PREVIEW、VTC_TRIAL_CONFIG_EDIT 或 VTC_RELEASE_RC/PRE2）。
- 使用 pinned VitaSDK image `041d18c85aa5`、Rubi/BearSSL/SQLite/catalog 重新編譯 broker、hybrid、manager。Docker 的 worktree git config 必須由 `/` 執行後再 cd `/src`；先前建置中止未產生包。SQLite manager 重新以既有 flags 加 SQLITE_ENABLE_MEMSYS5 編譯。原有 linker/locale warnings 仍在。
- 新測試包 `build/pr1-package/manager/VitaTranslate-Beta8-Integration-Test.vpk`，1,693,152 bytes，SHA256 `ea16336e13e4f7f9f92cfd2606f80f046863429b3e7f96caec454bfc83b97bc5`，SFO `VTTR00001` / `01.12`，immutable release ID `9e40fc2558c41e89`。manager/broker shared build digest `e980fe3b2e54de90de0f80e227fbd6eda607da3f18c33da0a5fb79d4020ca15b`（source commit digest）。
- ZIP CRC、六個成員與獨立輸出逐 byte 核對通過；plugin SHA256 `682634d344a82a269e2469a5cd106b11ba2e43c5d0f4e4b03cd91e2a534c50e6`，broker SHA256 `693177c75ef85ac66e1b8345d605c73bebc72479f6d42318c9104232f6c31788`；釘選 profiles 一致。沒有私人配對 payload。配套桌面資產暫存 `build/pr1-package/desktop-assets/`，兩個 dummy pairing export 與 VitaSDK 輸出逐 byte 一致。原 tracked desktop-assets 尚未替換；macOS/Windows App 尚未封裝，Windows 實測未做。
- 尚未傳輸或安裝 PSV。正式 GitHub main、README、release、現行實機版及原工作樹保持不動。下一步實機驗證完整 VPK（覆蓋安裝、設定套用、重新啟動、再次開管理器確認 core/清理、Save 1/2、其他 Hook 遊戲）；確認之前不推送、不刪除備份。原測試插件保留於原工作樹。
