# 專案文件

這裡收錄功能說明、架構圖、遊戲規劃、問題排查與進度表。2026-11-20 整理資料夾，並對照本機程式更新繪製責任、初始化與相關手冊章節。沒有在這次整理中逐項重新驗證全部遊戲功能。

| 要查什麼 | 入口 | 範圍 |
| --- | --- | --- |
| 繪製順序、GPU 責任、初始化與解耦合 | [繪製與初始化架構](architecture/rendering.md) | 2026-11-20 對照本機原始碼 |
| 類別與持有關係 | [ClassArchitecture.drawio](architecture/ClassArchitecture.drawio) | 第 08、12、14、23 頁已更新；其他頁仍有標示日期的既有快照，不能當作全專案已同步 |
| 相機持有、設定與運算依賴 | [CameraArchitecture.drawio](architecture/CameraArchitecture.drawio) | 相機專用圖，本次移動位置；沒有全面重查相機行為 |
| 功能、設定位置與限制 | [功能說明書](V2_Function_Manual/README.md) | 分章查閱；各章的本機更新範圍見說明書首頁 |
| Lucian 動作事件（判定、音效、粒子、運鏡）的設定方法 | [動作事件操作說明](guides/lucian-action-events.md) | 2026-11-23 對照本機原始碼；運鏡尚未全面實測 |
| 已討論的遊戲規則與未實作規劃 | [遊戲規則](design/gameplay_rules.md) | 保留「暫定／尚未實作」標示，不能當作完成清單 |
| 建築碰撞框 | [建築碰撞排查](troubleshooting/building-colliders.md) | 配置格式與手修流程 |
| Foot IK 腳懸空 | [骨盆下降](troubleshooting/foot-ik-pelvis-drop.md) | 問題原因、修正方式與限制 |
| Foot IK 拖地 | [接地範圍](troubleshooting/foot-ik-contact-range.md) | SearchDown 合併紀錄與仍待處理的取捨 |
| 煞車動作被吸回、前傾、偏向 | [RunToStop 的 Root Motion](troubleshooting/root-motion-run-to-stop.md) | Root Motion 原理、進入條件、衝刺接煞車的腰固定、遇過的症狀 |
| 折返跑轉向、位移不對 | [RunTurn180 的 Root Motion](troubleshooting/root-motion-run-turn.md) | 旋轉與位移怎麼搬到角色、混合姿勢的重新放置、可能的症狀 |
| 專案進度 | [ProjectProgress.xlsx](ProjectProgress/ProjectProgress.xlsx) | 本次保留原檔，沒有重算或更新完成狀態 |
| 舊版功能盤點 | [a158467 歷史快照](archive/function_manual_a158467/README.md) | 固定 commit 的 F001–F307，供現行說明書的「原 Fxxx」追溯使用 |

## 現行說明與歷史資料

`architecture/` 說明目前查證的責任分工，`guides/` 放設定與操作說明，`design/` 放規劃，`troubleshooting/` 放仍有參考價值的問題紀錄，`archive/` 保存有明確版本與追溯用途的快照。

舊的 `RenderingFlow-2026-10-23.md` 混有數個階段的流程、未完成事項與當時的建置紀錄，已由現行的繪製架構說明取代並移除。舊版歷史快照不因日期較早就刪除；它仍是功能編號的查閱來源，也不能拿來描述本機最新行為。

本次是文件與原始碼的靜態核對，沒有啟動遊戲驗證畫面、操作或載入時間。編譯結果與遊戲實測需分別判讀。
