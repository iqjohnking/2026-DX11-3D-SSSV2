# V2 專案功能說明書

本書逐項說明前次功能盤點的 F001 至 F307，共 17 章。內容包含用途、觸發條件、實際處理流程、設定位置、系統關聯及限制，並附固定版本的程式碼連結。各章可獨立閱讀，也可在合併版搜尋功能編號、類別名稱或設定鍵名。

## 版本與查證範圍

| 項目 | 範圍 |
| --- | --- |
| 專案 | [iqjohnking/2026-DX11-3D-SSSV2](https://github.com/iqjohnking/2026-DX11-3D-SSSV2) |
| 原始碼快照 | [`a158467b4fc2ca50f66253de83daeb976f22a2fc`](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/commit/a158467b4fc2ca50f66253de83daeb976f22a2fc) |
| 整理日期 | 2026 年 11 月 15 日 |
| 主要依據 | 此快照的 Source、shader、assets JSON 與呼叫端 |
| 查證方式 | 靜態閱讀實作、資料及接入位置，核對條目涵蓋與來源路徑行號 |
| 執行驗證 | 本次未編譯或啟動 Windows 遊戲，畫面效果及操作手感仍需遊戲內確認 |

說明中的「目前」均指上述快照，不包含尚未推送到 GitHub 的本機變更。來源連結需具備此私人儲存庫的讀取權限。

## 如何理解 307 個條目

307 是本書與原盤點對照的索引數量，不能直接當作 307 個互不重疊、全部已接入遊戲的獨立功能。原清單將系統、子行為、共用元件及編輯工具放在同一層，有些條目同時涵蓋數項能力。本書保留編號以便查找，並依實作修正名稱、條件及狀態。

例如 F097 與 F098 分別說明 Focus Radius 的緩衝與回中，兩者共用一個系統。F155 同時涵蓋調色與 FXAA。F006 原先寫到的類比推量變速沒有在角色移動端成立。閱讀時應以各項的條件及限制判斷實際能力。

| 狀態 | 閱讀方式 |
| --- | --- |
| 遊戲已接入 | 可在目前遊戲流程找到呼叫或資料套用位置，仍未代表本次已完成遊戲內驗證 |
| 僅 Debug | 開發版提供的編輯、預覽或偵錯能力，Release 不提供該工具流程 |
| 共用能力 | 元件或 API 已有實作，特定使用方式可能尚無正常遊戲呼叫端 |
| 盤點修正 | 原名稱或描述過度、混合數個條件，或現有程式行為需要另加限定 |

## 已確認的重要修正

| 條目 | 核對後的實際情況 |
| --- | --- |
| F006 類比移動 | 玩家一般移動會正規化方向，再使用步態速度，沒有將搖桿推量比例直接乘進移動速度 |
| F007 加速 | 加減速機制存在；目前 Walk 有起步加速，Jog 與 Run 的起步速度等於最高速度，須區分機制及設定效果 |
| F013 閃避接跑步 | 前閃開始時保存資格，結束時檢查方向與慢走狀態，不要求閃避鍵仍按住 |
| F051 無人機瞄準 | 未鎖定的 3D 瞄準使用攝影機視線，角色前方與平面瞄準輸入屬 2D 分支 |
| F068 敵人發現玩家 | 敵人取得建立時指定的目標參照，再用距離等條件決策，沒有一般化的全角色感知搜尋 |
| F081 放電去重 | 目前是一輪放電共用一個命中旗標，不是為每名玩家建立個別命中紀錄 |
| F126 Foot IK | 已有骨盆下降與平滑修正，舊 README 的未完成敘述不能作為目前結論 |
| F185 身體推擠 | BodyPushWeight 直接參與修正位移比例，較大值取得較大位移份額；編輯器提示與公式存在不一致 |
| F231、F307 共用工具 | 音源暫停恢復、Assimp 診斷等須區分元件實作及目前遊戲接入情況，詳見各條目 |
| F289 動畫素材編輯 | 一般設定方法限制已載入素材變更；Debug 編輯套用可先重建控制器，再安全替換 |
| F292、F294 設定套用 | 裙布、耳朵與子彈樣式等具備即時套用途徑，Foot IK 共通值及彈幕排列另有重啟要求，詳見編輯器章 |

各章還列出更細的條件與限制。README 保留歷史實作紀錄，與此快照程式碼不一致時，本書依程式碼說明。

## 建議閱讀順序

想理解玩家控制與戰鬥，可先讀第 1、2 章，再接第 3、4、5 章。想理解攝影機避牆及遮擋淡化，可從第 6 章進入，再對照第 8、10 章。想理解裙子與耳朵晃動、腳部貼地與動畫混合，可讀第 7 章，再接第 9 章。想調整數值或編輯關卡，可先讀第 16 章，再回到相關功能條目。

| 系統層 | 主要責任 | 相關章節 |
| --- | --- | --- |
| Game 排程 | 安排輸入、場景、世界、碰撞、相機與渲染的先後 | 11、14、15 |
| 動作與角色 | 根據輸入及 JSON 規則決定動作，提出移動、動畫與攻擊要求 | 1 至 5 |
| 移動與碰撞 | 解算地形位移、身體推擠、接觸通知及子彈路徑命中 | 10 |
| 動畫及顯示姿勢 | 取樣與混合、Root Motion、Foot IK、耳朵及裙子模擬 | 7 |
| 相機 | 追蹤、構圖、縮臂避障及遮擋物淡化 | 6 |
| 世界繪製 | 材質、陰影、HDR、後處理、粒子與劍光 | 8、9、15 |
| 操作介面 | HUD、暫停、拍照、個人設定與音效控制 | 12、13 |
| 開發工具 | 編輯配置與共用設定，觀察執行狀態及碰撞 | 16、17 |

## 設定資料的分界

| 位置 | 內容與保存範圍 |
| --- | --- |
| `assets/stage/*.json` | 關卡物件配置、Area、相機與光照 Profile |
| `assets/settings/*.json` | 跨關卡共用的角色、戰鬥、粒子、渲染、UI 及音效設定 |
| `assets/animation_settings/*.json` | 動畫素材性質及動畫之間的轉場設定 |
| 執行檔旁 `config/*.json` | 本機玩家偏好與 Debug 工具版面 |

關卡 Save 與共用設定 Save 的保存對象不同。遊戲中角色移動、敵人死亡等執行結果不會自動寫回作者配置。各項說明會指出即時套用、重新載入及重啟關卡的差異。

## 常用名詞

| 名詞 | 本書中的意思 |
| --- | --- |
| Action | 動作規則與流程，例如 AttackA 或 DashForward |
| Phase | 同一動作中的階段，例如蓄力、揮刀、收招、落地 |
| Animation | 顯示姿勢的動畫素材與播放狀態，可與正式動作時計分開 |
| Profile | 可供 Area 選用的一組相機或光照設定 |
| Body | 角色實體移動與推擠用途的碰撞體 |
| Hurt | 接受傷害用途的碰撞體 |
| Attack | 提交攻擊資訊的碰撞體 |
| Sensor | 感測用途的碰撞體，例如精準迴避 |
| Emitter | 持有粒子發射設定與發射控制的元件 |
| Alpha Dither | 依畫面圖樣裁切像素，表現透明與淡出 |

## 尚未完成的預留功能

以下保留入口或規劃，不能由按鍵名稱推論效果已完成，亦未增加到 F001 至 F307 的索引數量。

| 項目 | 目前情況 | 主要依據 |
| --- | --- | --- |
| 一般互動與對話 | 輸入會呼叫 TryInteract，方法回傳 NotImplemented | [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L779) |
| 自爆 | 有按住與放開訊號，長按成立及效果入口仍預留 | [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L803) |
| 子機 Program | 呼叫入口存在，TryFireProgram 仍回傳 false | [LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L257) |
| Special1、恢復道具、手電筒及左右道具欄 | 已保留輸入訊號，未具備對應完整遊戲效果 | [InputActions.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L274) |
| 畫面外鎖定提示 | LockOnUI 留有待決定事項，沒有畫面邊緣提示實作 | [LockOnUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/LockOnUI.cpp#L55) |
| 玩家改鍵 | 目前以程式中的綁定表提供操作對應，設計文件標為尚未實作 | [gameplay_rules.md](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/docs/gameplay_rules.md#L5) |


## 分章目錄

| 章節 | 條目範圍 | 條目數 |
| --- | --- | --- |
| [第 1 章　玩家基本操作與動作](chapters/01_player_actions.md) | F001 至 F025 | 25 |
| [第 2 章　戰鬥規則、判定與受擊](chapters/02_combat.md) | F026 至 F044 | 19 |
| [第 3 章　劍與無人機](chapters/03_equipment.md) | F045 至 F056 | 12 |
| [第 4 章　鎖定目標](chapters/04_lock_on.md) | F057 至 F065 | 9 |
| [第五章 敵人與敵方攻擊](chapters/05_enemies.md) | F066 至 F086 | 21 |
| [第 6 章　攝影機](chapters/06_camera.md) | F087 至 F108 | 22 |
| [第七章 動畫、IK 與角色晃動](chapters/07_animation_physics.md) | F109 至 F130 | 22 |
| [第 08 章　材質、光影與後處理](chapters/08_rendering.md) | F131 至 F155 | 25 |
| [第九章 粒子、劍光與視覺演出](chapters/09_effects.md) | F156 至 F174 | 19 |
| [第十章 碰撞、地形與移動解算](chapters/10_collision_terrain.md) | F175 至 F193 | 19 |
| [第 11 章　場景、關卡與遊戲流程](chapters/11_scene_flow.md) | F194 至 F207 | 14 |
| [第十二章 HUD、暫停與玩家設定](chapters/12_ui_preferences.md) | F208 至 F225 | 18 |
| [第十三章 音效](chapters/13_audio.md) | F226 至 F235 | 10 |
| [第十四章 輸入、視窗與執行環境](chapters/14_input_window.md) | F236 至 F251 | 16 |
| [第 15 章　模型、資源與共用繪製能力](chapters/15_resources.md) | F252 至 F264 | 13 |
| [第十六章 關卡與參數編輯工具](chapters/16_editor.md) | F265 至 F296 | 32 |
| [第十七章 偵錯與效能觀察](chapters/17_debug.md) | F297 至 F307 | 11 |

## 查閱方式

使用 F001 至 F307 對照原始清單。每項附固定版本的程式碼連結與行號，點開可查閱實作。

完整合併版見 V2_Function_Manual.md，各章亦可獨立閱讀。
