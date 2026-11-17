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
| 第 1 章　玩家基本操作與動作 | F001 至 F025 | 25 |
| 第 2 章　戰鬥規則、判定與受擊 | F026 至 F044 | 19 |
| 第 3 章　劍與無人機 | F045 至 F056 | 12 |
| 第 4 章　鎖定目標 | F057 至 F065 | 9 |
| 第五章 敵人與敵方攻擊 | F066 至 F086 | 21 |
| 第 6 章　攝影機 | F087 至 F108 | 22 |
| 第七章 動畫、IK 與角色晃動 | F109 至 F130 | 22 |
| 第 08 章　材質、光影與後處理 | F131 至 F155 | 25 |
| 第九章 粒子、劍光與視覺演出 | F156 至 F174 | 19 |
| 第十章 碰撞、地形與移動解算 | F175 至 F193 | 19 |
| 第 11 章　場景、關卡與遊戲流程 | F194 至 F207 | 14 |
| 第十二章 HUD、暫停與玩家設定 | F208 至 F225 | 18 |
| 第十三章 音效 | F226 至 F235 | 10 |
| 第十四章 輸入、視窗與執行環境 | F236 至 F251 | 16 |
| 第 15 章　模型、資源與共用繪製能力 | F252 至 F264 | 13 |
| 第十六章 關卡與參數編輯工具 | F265 至 F296 | 32 |
| 第十七章 偵錯與效能觀察 | F297 至 F307 | 11 |

## 查閱方式

使用 F001 至 F307 對照原始清單。每項附固定版本的程式碼連結與行號，點開可查閱實作。

完整合併版見 V2_Function_Manual.md，各章亦可獨立閱讀。


# 第 1 章　玩家基本操作與動作

本章對應 F001 至 F025。正常遊玩時，`LucianCharacter::UpdateFrame()` 讀取操作，交 `LucianActionController::HandleInput()` 選擇動作，再由 `Update()` 推進動作時計、移動與通常狀態。實際地形位移交 `CharacterMovementComponent`，顯示交動畫控制器，劍與判定在角色姿勢更新後同步。一般移動與排他動作共用排程，但各動作保有自己的開始、更新及結束流程。

所有說明依固定版本靜態核對，沒有執行遊戲。動作調整值在 [lucian.json](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/lucian.json)，素材及循環定義在 [lucian_animations.json](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/animation_settings/lucian_animations.json)。欄位未在個別動作列出時，會使用同檔 actionDefaults 或 phaseDefaults。戰鬥窗口詳見第 2 章，骨骼混合與 IK 詳見第 7 章，物理詳見第 10 章。

本章有一項盤點修正，F006 原先宣稱的搖桿推量變速未在角色移動端成立。F013 也補正了接跑步的條件，結束時檢查方向與慢走狀態，不要求閃避鍵仍按住。

### F001 一般待機

**實作狀態**　遊戲已接入。

沒有移動輸入、角色已接地且沒有排他動作時，`UpdateLocomotionState()` 依角色模式選擇 Idle。它更新顯示動畫與 ActionState，讓站立成為後續移動、跳躍及攻擊的共用起點。切換通常交給動畫控制器混合，重複要求相同動畫不會每幀從頭重播。

設定位於 `lucian.json.actions.Idle.phases`，素材與循環性在 `lucian_animations.json.animations.Idle`。待機本身沒有固定結束時間，輸入是否能出招仍由 freeTransitions 判斷。角色在空中、死亡、受擊擊退或預覽時，會經其他流程處理，不能只看沒有按鍵就認定正在一般待機。 進入 Idle 不會重設體力、裝備資源或場景物件，只改變角色目前動作與顯示。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L284)。

### F002 戰鬥待機

**實作狀態**　遊戲已接入。

攻擊輸入及出招會將角色設為 Combat 模式。已接地、沒有移動時，通常狀態選擇 CombatIdle，保留持劍戰鬥姿勢。控制器只累計連續播放戰鬥待機的時間，達到 timeoutSeconds 後切回 Normal 並選擇 Idle；移動、空中或落地期間會清除這段累計。

目前 `actions.CombatIdle.timeoutSeconds` 為 3 秒，動畫素材另由動畫定義讀取。這個模式也決定劍的手持或背負，與 F047 相連。它表達主角的持劍狀態，程式沒有在此依敵人是否發現玩家來計算全域交戰狀態，因此不能將它直接等同敵人警戒系統。 只有連續戰鬥待機會觸發自動收劍，移動中持劍不會靠同一倒數自行結束。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L337)。

### F003 慢走

**實作狀態**　遊戲已接入。

有移動方向且 Walk 請求有效時，通常移動選用 Walk 的速度及動畫。ApplyMovement 讀取方向、限制轉向，再將計算出的水平速度交給 CharacterMovementComponent 處理牆面、坡面與接地。Walk 請求同時優先於 Run 意圖，避免慢走時仍沿用跑步。

目前 `actions.Walk` 設定起步速度 1、最高速度 3、加速度 9，動畫播放倍率為 0.6，左右腳步聲由循環事件觸發。數值都可經角色資料檔調整。慢走與慢跑共用動作排程，地形或排他攻擊仍可阻止實際位移；朝向與速度的細節見 F007、F008。 目前鍵盤的慢走要求由 Ctrl 提供，手把左搖桿的小推量不會自動轉成此請求。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L165)。

### F004 慢跑

**實作狀態**　遊戲已接入。

有移動方向、沒有慢走及跑步請求時，通常狀態選用 Jog。它提供一般移動的預設步態，使用相同的方向、轉向及地形解算管線，顯示端則播放 Jog 動畫並依事件產生腳步聲。離地後仍會參照目前步態速度，但另外套用 AirIdle 的上限。

目前 `actions.Jog` 的 startSpeed 與 maxSpeed 都為 6，playbackSpeed 為 1.2。沿用 actionDefaults 的 acceleration 為 0，因此目前設定會直接到達目標速度。系統雖提供加減速欄位，仍應分開看待目前資料的效果。沒有搖桿推量到 Jog 速度的比例映射，相關修正見 F006。 慢跑的聲音時點使用完整素材比例，所以播放倍率也會改變實時間的步聲頻率。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L165)。

### F005 跑步

**實作狀態**　遊戲已接入。

跑步由輸入中的 Run 請求、前閃後保留的跑步意圖，或精準迴避結束後的 Run 接續啟動。控制器在有方向且未慢走時選擇 Run 速度與動畫，並保存最近跑步方向，讓反向輸入能進入 RunTurn180。停止輸入、要求慢走或停用操作會清除跑步意圖。

目前 `actions.Run` 的 startSpeed 與 maxSpeed 都為 9，方向記憶為 0.25 秒，播放倍率為 1.2。它依一般移動管線碰撞，沒有獨立穿透地形的位移。跑步也不等同所有時候都以 9 移動，轉向降速、空中上限、地形阻擋及其他動作均會影響最終結果。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L68)。

### F006 類比移動方向輸入與推量變速的盤點修正

**實作狀態**　原盤點需修正。類比方向輸入已接入，推量變速未實作。

盤點修正。原清單將此項寫成「依類比搖桿輸入量調整移動」。目前可以確認的是類比方向輸入。BuildMoveDirection 會將輸入換到相機或區域座標，ApplyMovement 隨後把水平向量正規化，再乘 Walk、Jog 或 Run 的速度。有效方向的長度沒有繼續乘進移動速度。

因此小推與大推會提供方向與是否超過輸入門檻的差異，但此段程式沒有完成推量比例變速。步態速度仍由 `actions.Walk/Jog/Run` 設定。此項保留原編號供對照，應列為原盤點描述過度，不能把它當作已完成的「類比推量控制行走速度」功能。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L204)。

### F007 起步加速、降速與停止

**實作狀態**　遊戲已接入。

StepLocomotionSpeed 讓目前速度向目標速度靠近。起步先保證至少達到 StartSpeed，再依 Acceleration 逐步上升；目前速度較快時依 Deceleration 降速。放開一般移動輸入後，控制器可沿最後方向逐漸減速，直到停止。排他動作的停止則使用該動作的速度結果。

欄位位於 `actions.Walk/Jog/Run` 的 startSpeed、maxSpeed、acceleration、deceleration。值為 0 的加減速度表示立即抵達目標。目前 Walk 有加速，Jog 與 Run 的起步速度等於最高速度，預設減速度為 0。應將「具備可調加減速機制」與「目前所有步態皆平滑加速」區分。 從較快動作回到慢走時，同一函式也能處理向較低目標速度的下降。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L17)。

### F008 移動朝向與轉彎速度控制

**實作狀態**　遊戲已接入。

一般移動先求輸入方向的水平角，再用 TurnDegreesPerSecond 限制每幀轉向。Free3D 接地時會同時讓移動方向畫出轉彎曲線，依轉角與 MinimumTurnSpeedScale 降低速度；模型朝向則以有限角速度追上移動方向。剛好反向時保留上次轉向符號，避免方向抖動。

相關設定位於各步態的 turnDegreesPerSecond 與 minimumTurnSpeedScale。SideAxis、Rail 使用另一種依剩餘朝向角度計算的速度縮放，以免未轉身便向限制軸反向滑走。這裡處理一般移動，攻擊方向及 RunTurn180 分別由 F029 與 F009 處理。 角色的顯示朝向與實際移動方向因此可能短暫不同，這屬於曲線轉彎流程的一部分。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L206)。

### F009 跑步中的 180 度轉身

**實作狀態**　遊戲已接入。

跑步方向記憶尚有效、有新方向且沒有慢走請求時，CanStartRunTurn 將新方向與先前跑步方向做內積比較。符合 RunTurn180.DirectionDot 並通過接續規則後開始轉身動畫。動畫控制器提取 Root Motion，動作層將位移轉為世界速度、旋轉差加入角色朝向，再交移動元件解算。

`actions.Run.directionMemorySeconds` 與 `actions.RunTurn180.directionDot` 控制觸發範圍，播放方式由 RunTurn180.phases 決定。混合來源另做座標補正，避免角色移動後姿勢跳回。它需要可用的方向記憶與素材，普通慢走轉向不會直接套用此動作。 真正觸發仍由 freeTransitions 的 move 規則安排，有其他已保存動作時不會搶先轉身。

主要實作見 [LucianAction_RunTurn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_RunTurn.cpp#L20)。

### F010 前閃避

**實作狀態**　遊戲已接入。

目前 freeTransitions 以 dashPressed、grounded=true、hasDirection=true 選擇 DashForward。開始時先切換動畫，再建立正式動作、清理前一動作狀態，將當下世界輸入方向保存為 m_DashDirection，並把角色朝向轉到此方向。後續閃避維持開始方向，不持續讀新輸入重新導航。

設定在 `actions.DashForward`，包含 MaxSpeed、加減速時間與 Main 階段長度。位移仍通過地形碰撞，受傷判定及精準迴避感測由 F041、F042 處理。接地與取消窗口取決於 JSON 規則，不能只呼叫開始函式就忽略所有動作限制。 開始動畫失敗會拒絕動作，不會先消耗整段位移後才發現缺少素材。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L31)。

### F011 後閃避

**實作狀態**　遊戲已接入。

目前 freeTransitions 在 dashPressed、已接地且沒有移動方向時選擇 DashBackward。EnterDash 依動作開始時的角色水平角，將角色局部後方換成世界方向，讓角色往身後退開；角色朝向本身保持，模型素材的朝向修正交動畫定義處理。

`actions.DashBackward` 可獨立調整速度、加減速時間與持續時間，目前與前閃同為最高速度 12、總長 0.7 秒。它不取得前閃的跑步接續資格，也不在閃避途中追隨新的方向輸入。受傷免疫、精準迴避及被地形阻擋的行為仍使用共用管線。 本次方向保存後不再跟隨攝影機的旋轉改寫，所以後退軌跡保持一致。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L44)。

### F012 閃避速度曲線

**實作狀態**　遊戲已接入。

GetDashSpeedAt 依閃避經過時間計算速度比例，起段線性推進比例後套 SmoothStep，中段維持最高速，結尾用同曲線減速。UpdateDashVelocity 取當幀有效區間中點評估速度；若此幀跨越動作結束，再依有效時間比例縮小速度，避免最後一幀多走整幀距離。

參數是各 Dash 的 maxSpeed、accelerationSeconds、decelerationSeconds 及 Main.durationSeconds。目前加速 0.08 秒、減速 0.18 秒，總長 0.7 秒。這是時間曲線的近似積分，真正位移仍可能因牆面、地形及時間步細分而縮減。 前閃與後閃各自讀取自己的參數，因此能調成不同的爆發速度與收尾感。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L15)。

### F013 前閃結束後接續跑步

**實作狀態**　遊戲已接入。

前閃開始時保存是否未要求慢走，作為 CanContinueDashAsRun 的資格。閃避時間結束時，如果仍有方向且未要求 Walk，就設定 m_HasRunIntent，保存閃避方向及跑步方向記憶，再結束閃避。一般狀態會據此選擇 Run，讓玩家從短促閃避接到持續移動。

設定主要沿用 DashForward 的時間與 Run 的方向記憶及速度。後閃沒有此資格；開始前要求慢走、結束時無方向或後續停止輸入，均不會保留相同跑步效果。此功能以資格與方向判斷，結束時不要求 Dash 按鍵仍持續按住，與舊 README 的說法有差異。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L91)。

### F014 地面跳躍

**實作狀態**　遊戲已接入。

JumpStart 接續被接受後，BeginJumpStart 只設定地面跳躍請求，真正起跳由稍後的移動元件一次套用初速度。移動完成後，UpdateLocomotionState 讀取 HasJumpedThisFrame，選擇 JumpStart 動畫、建立階段時計及事件。這樣可避免同一幀因先處理輸入、後選動畫而重複積分移動。

`actions.JumpStart.jumpVelocity` 目前為 8.5，重力則在 movement 設定。CanStartAction 要求接地，freeTransitions 另允許 0.15 秒緩衝，故接近落地的輸入可等待接地。跳躍不保證穿過上方地形，天花板與空中移動仍受移動元件限制。 目前 Space 或手把 A 提供跳躍輸入，長按緩降則由另一個 PodHold 動作負責。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L34)。

### F015 二段跳

**實作狀態**　遊戲已接入。

空中 JumpPressed 優先嘗試 DoubleJump。CanStartAction 檢查未接地且尚未用過二段跳；BeginDoubleJump 重啟 JumpStart 素材，套用 DoubleJump 的播放設定，保存一次垂直初速請求並消耗次數。下一次移動更新把目前垂直速度替換成指定初速，接地時恢復可用次數。

數值在 `actions.DoubleJump`，目前 jumpVelocity 為 8.5。它重用起跳素材，仍有獨立動作狀態及事件。空中輕攻擊的小跳沒有消耗此計數，相關演出見 F216。擊退、死亡或停用操作會阻止新動作，不能藉由二段跳直接取消所有狀態。 同一次跳躍動畫尚未播完也能重啟二段跳，畫面會從當前姿勢重新混合。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L46)。

### F016 一般空中的水平移動

**實作狀態**　遊戲已接入。

一般跳躍與落下仍進入 ApplyMovement，依目前 Walk、Jog、Run 意圖計算水平方向及速度，但最高速度取該步態與 AirIdle.MaxSpeed 的較小值。速度再交 CharacterMovementComponent，與垂直重力共同解算。這提供一般空中方向控制，並延續角色朝向更新。

上限在 `actions.AirIdle.maxSpeed`，目前為 9；步態本身另有速度及轉向設定。AirAttack、AirHeavyAttack、PodHold、JustEvadeAttack 被分類為專用空中動作，各自分派位移函式，因此不能把一般空中控制規則套到每種空中攻擊。空中輕攻擊保留慣性，重攻擊使用垂直階段曲線。 初次跳躍的當幀也會先採用空中速度上限，避免起跳一瞬間留下地面特例。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L171)。

### F017 空中待機與落下狀態

**實作狀態**　遊戲已接入。

角色不再接地時，通常狀態保留尚未結束的 JumpStart，起跳階段完成後選擇 AirIdle 並記錄 Airborne。若從平台直接走出，也能由接地結果進入此流程。姿勢選擇與物理下降分工，AirIdle 顯示動畫，移動元件繼續施加重力與地形碰撞。

設定在 `actions.AirIdle` 及動畫定義的 AirIdle，重力在 movement。這個狀態沒有固定自然結束時間，主要由接地或其他合法空中動作取代。空中重攻擊、抓無人機等排他空中動作先走專用更新，避免一般落下選擇提前覆蓋它們。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L325)。

### F018 落地動作與後續狀態切換

**實作狀態**　遊戲已接入。

移動元件在本幀由空中轉成接地時，UpdateLocomotionState 選擇 Land。沒有移動輸入時會保持尚未結束的落地階段，完成後回到一般或戰鬥待機；有移動輸入時可選擇對應步態。空中攻擊先執行自己的著地清理，再交還通常狀態處理。

設定在 `actions.Land.phases`，目前播放速度為 1.5，落地聲也由此階段事件定義。它依據實際接地結果，不只用高度或動畫播放時間猜測。空中重攻擊另有自身 Landing 階段及固定戰鬥待機出口，應與普通 Land 分開看待。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L329)。

### F019 地面輕攻擊第一段

**實作狀態**　遊戲已接入。

地面輕攻擊經 freeTransitions 選擇 AttackA。BeginAttackA 切換動畫、建立動作及時計、進入戰鬥模式並準備劍；它固定使用起招時的角色前方，不向當下方向輸入轉身。Main 揮刀完成後進 Recovery 收招，收招末段可由移動取消，其他連段及取消由 JSON 規則判定。

`actions.AttackA` 目前傷害 10、Light 反應，主階段前進 1.2，判定在階段 20% 至 65%。Recovery 最長 0.5 秒，末 0.1 秒允許移動。這些時間分別控制判定、前進與接續，修改其中一個不會自動改其他窗口。 開始攻擊只準備武器，劍的傷害判定仍須等 HitboxOn 事件才會啟用。

主要實作見 [LucianAction_AttackA.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackA.cpp#L6)。

### F020 地面輕攻擊第二段

**實作狀態**　遊戲已接入。

AttackA 的合法 LightAttackPressed 接續選擇 AttackB。開始函式接收保存的方向，交 EnterSwordAttack 設定推進與轉向；Main 結束後進入 AttackBRecovery，結束或移動取消後返回通常狀態。AttackB 的流程獨立保留，與第一段共用前進、轉向及劍判定機制。

目前 `actions.AttackB` 傷害 10，沿用 Medium 受擊強度但將擊退速度改為 12，前進距離為 1。Recovery 最長 0.8 秒，末 0.1 秒可移動取消。接第三段的整招窗口與 0.12 秒緩衝寫在 transitions，長按旋轉派生也另有規則。 若沒有新的方向，第二段會使用角色起招時的前方，仍能正常接續攻擊。

主要實作見 [LucianAction_AttackB.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackB.cpp#L6)。

### F021 地面輕攻擊第三段

**實作狀態**　遊戲已接入。

AttackB 的接續規則可啟動 AttackC。開始時同樣取得接續方向、進入戰鬥並清理前一動作；UpdateAttackC 依階段的有效長度結束，沒有 A、B 那種獨立收刀階段。它仍可在設定的後段以閃避、跳躍或長按旋轉派生離開。

目前 `actions.AttackC` 傷害 20、Heavy 強度、前進距離 2，擊退速度 30 並帶向上速度 5。主階段 durationSeconds 為 1.5，播放速度為 1.2，實際長度受動畫範圍與上限共同決定。第三段長按規則目前要求 0.25 秒，詳見 F027，連續點按本身不符合長按條件。 重擊反應使用命中當時決定的方向，後續角色旋轉不會把已施加的擊退重新帶向別處。

主要實作見 [LucianAction_AttackC.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackC.cpp#L6)。

### F022 空中輕攻擊

**實作狀態**　遊戲已接入。

空中 LightAttackPressed 可進入 AirAttack。開始時保存原本朝向並提出一次小跳請求，更新時保留起招前的水平慣性、按設定圈數旋轉，將垂直速度替換為小跳速度。每次小跳後乘 HopDecay，連續空中攻擊的升力因此遞減；接地時會恢復倍率。

目前 `actions.AirAttack` 傷害 5、Light 強度，持續 0.4 秒、轉兩圈、起跳速度 5、衰減 0.5。期間不由新移動輸入改變水平慣性，結束或落地才依輸入校正出口朝向。這個小跳與二段跳分開，沒有消耗二段跳次數。 攻擊期間先旋轉角色再同步裝備，劍的判定與當幀顯示姿勢保持相同來源。

主要實作見 [LucianAction_AirAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AirAttack.cpp#L27)。

### F023 地面重攻擊

**實作狀態**　遊戲已接入。

地面 HeavyAttackPressed 依 freeTransitions 啟動 HeavyAttack，先經 Charge 階段，再進 Main 揮刀。BeginHeavyAttack 設定動作、攻擊方向與事件，UpdateHeavyAttack 依階段結束條件前進。進 Main 後使用共用攻擊前進、轉向及劍身判定，揮刀完成即返回通常狀態。

`actions.HeavyAttack` 目前基礎傷害 10、Heavy 受擊強度，前進距離 1。Charge 使用較慢的動畫速度與 holdClipRatio 停格，Main 從素材 20% 繼續。按鍵放開也必須先播放到指定停格位置，不能假設輕點就完全跳過所有準備動作；蓄力等級另見 F024。 蓄力期間沒有另外啟用近戰判定，主階段才依事件開啟實際傷害窗口。

主要實作見 [LucianAction_HeavyAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_HeavyAttack.cpp#L20)。

### F024 重攻擊蓄力與等級

**實作狀態**　遊戲已接入。

Hold 階段持續讀 HeavyAttackHeld，第一次放開時保存該階段已經過秒數，之後重新按住也不會重啟同次蓄力。離開 Hold 時，EnterPhase 遍歷 chargeLevels，挑選達到 minSeconds 的最高項，後續 GetActiveAttack 便回傳該等級的攻擊資料。

目前 `actions.HeavyAttack.chargeLevels` 有一個 1.5 秒門檻，將傷害改為 20、擊退速度改為 40；0.8 秒與 1.5 秒另有火焰事件。放開後為補完前段動畫而經過的時間不計入蓄力。這是資料驅動的分級結果，沒有無限線性增加傷害的計算。 攻擊強度、擊退與傷害可整組覆寫，等級資料的用途不限於只增加傷害數字。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L1034)。

### F025 空中重攻擊的四階段

**實作狀態**　遊戲已接入。

空中 HeavyAttackPressed 啟動 AirHeavyAttack，依 Rise、Hover、Fall、Landing 推進。Rise 將指定高度按 SmoothStep 分配成垂直速度，Hover 等時間與素材停格條件，Fall 指定下降速度並等接地，Landing 關閉攻擊判定後收尾。接地優先於時間，即使上升中碰到地面也可直接進落地階段。

目前 `actions.AirHeavyAttack` 上升 1、上升時間 0.5 秒、下降速度 20、落地收尾 0.25 秒，傷害 25。位移經碰撞解算，沒有一般地面前進或回軌補正。完成後固定接 CombatIdle，該出口不因移動輸入改成跑步。 Hover 的結束檢查包含素材是否到停格位置，不能把這個欄位名稱理解為按住重攻擊不放。

主要實作見 [LucianAction_AirHeavyAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AirHeavyAttack.cpp#L47)。

# 第 2 章　戰鬥規則、判定與受擊

本章對應 F026 至 F044。角色輸入先經動作規則，正式動作再產生事件與攻擊資料。劍的姿勢同步後建立 Attack Collider，碰撞系統統一收集接觸，角色決定是否扣血，CharacterBase 負責體力與受擊反應。幾何判定、攻擊生效時間及每招可命中次數是三個互相配合的機制。

主要數值在 [lucian.json](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/lucian.json)。這裡的時間與傷害僅描述固定版本資料，均可由設定變更。排他動作會限制一般移動，但前進、擊退及升空仍交給既有移動解算。碰撞系統完整流程見第 10 章，分身劍與粒子顯示見第 9 章。

精準迴避在此版本以閃避中的感測球接觸敵方攻擊成立，沒有另一組起手數幀的精準窗口。反擊則以起招時圈選的目標 ID 與事件造成多段傷害，分身劍的顯示不承擔實際命中判定。

### F026 地面旋轉攻擊

**實作狀態**　遊戲已接入。

SpinAttack 是可從輕攻擊派生的地面排他動作。開始時保存方向、建立動作時計並準備劍；更新時依 Phase.SpinTurns 旋轉角色，同時沿起招方向以 MaxSpeed 直進。旋轉與直進方向分開，避免身體每轉一圈就改變行進軌跡，結束時朝向直進方向並回到通常狀態。

目前 `actions.SpinAttack` 使用 AirAttack 素材、持續 0.8 秒、轉三圈、移速 4、傷害 5 及 Light 反應，並禁止崖邊落下。這個動作重用動畫素材，但開始條件、時間、地面位移與命中重置均有自己的實作。觸發窗口詳見 F027。 旋轉結束時會主動關閉攻擊窗口，軌跡粒子可由自己的壽命繼續淡出。

主要實作見 [LucianAction_SpinAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_SpinAttack.cpp#L12)。

### F027 長按派生旋轉攻擊

**實作狀態**　遊戲已接入。

長按由 transitions 的 attackHeld 與 holdSeconds 定義。HandleInput 每次更新累計目前規則仍符合輸入與條件的持續時間，UpdateCurrentAction 在推進原動作階段前再檢查長按規則。達到時間與窗口才開始 SpinAttack；規則列表改變或條件失效便重新計時。

目前 A、B 可在 Main 結尾以 Held 派生，沒有另設 holdSeconds；C 則在整招約 70% 至結束的窗口，要求持續 0.25 秒。因此「第三段長按」有明確秒數條件，而 A、B 的規則較寬。連續點按是否碰巧仍維持 Held 要看實際按放時序，程式使用按住訊號而非點擊次數。 同一個按住動作跨到另一招後，持續時間會依新的規則列表重新計算。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L564)。

### F028 攻擊前進距離與動畫窗口

**實作狀態**　遊戲已接入。

攻擊前進由 Phase 的 ForwardDistance、MoveStartClipRatio、MoveEndClipRatio 定義。GetAttackDistanceAt 將素材進度映射為已應前進距離，Update 比較本幀前後進度的距離差，再換成速度交給 ApplyMovement。如此進位移窗口、攻擊判定窗口及整招長度可以分別調整。

設定在 `actions.<動作>.phases`，例如 A 前進 1.2、B 前進 1、C 前進 2，目前窗口多為素材 10% 至 30%。撞牆而沒有走完的距離會直接消耗，取消時也不補完剩餘距離。這項用於指定的地面揮刀階段，空中重攻擊另以 Rise/Fall 控制垂直位移。 角色推進方向已在起招時保存，攝影機後續旋轉不會改變這次設定的前進路徑。

主要實作見 [LucianAction_AttackCommon.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackCommon.cpp#L94)。

### F029 連段輸入方向與攻擊轉向

**實作狀態**　遊戲已接入。

開始攻擊時，EnterSwordAttack 會保存有方向輸入時的世界方向，並計算從目前水平角到目標角的最短差。UpdateAttackTurnAndVelocity 在 TurnSeconds 內插值朝向，推進向量則保持保存的方向。先行輸入也保存當時方向，窗口開啟時沿該方向起招。

`actions.<動作>.turnSeconds` 控制轉向時間，0 代表立即轉向。B、C 與重攻擊使用這段轉向，A 與空中輕攻擊傳入零方向，保留起招前方。這裡沒有持續追蹤被鎖定敵人的自動追尾旋轉，鎖定瞄準與角色攻擊朝向是分開的用途。 同一招的正式開始才採用保存方向，等待窗口期間不會預先改變角色的實際朝向。

主要實作見 [LucianAction_AttackCommon.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackCommon.cpp#L17)。

### F030 先行輸入緩衝

**實作狀態**　遊戲已接入。

TryTransition 確認輸入與條件符合後，若窗口尚未打開但等待秒數在 bufferSeconds 內，就保存規則、方向及有效時間。每幀先扣除剩餘時間，TryConsumeBufferedAction 重新檢查窗口、條件與目標自身開始資格，成立時開始動作。這讓玩家能稍早按下連段或落地跳躍。

目前 A/B 的連段緩衝為 0.12 秒，部分閃避及跳躍為 0.15 秒。槽位只有一筆，新接受的請求會取代舊請求；不合規則的輸入不會任意覆蓋。動作結束、擊退、死亡、預覽等會清理紀錄，故它不構成可無限保存整串連段的佇列。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L457)。

### F031 取消與接續窗口

**實作狀態**　遊戲已接入。

接續規則可用整招或指定 Phase 的開始、結束比例定義有效窗口，並選擇末端是否排除。GetSecondsUntilWindowOpens 將比例換成該動作的有效秒數，處理尚未到達的後續階段，再由 TryTransition 判斷現在開始或先行保存。目標自身資格由 CanStartAction 另外確認。

規則位於 `actions.<動作>.transitions`。例如 A/B 在 Recovery 可接閃避或跳躍，C 在整招 80% 後才允許這些取消。Recovery 末端的普通移動取消則由 moveCancelTailSeconds 控制。Early Exit 動畫提前顯示只影響姿勢混合，沒有自動提前打開這些正式動作窗口。 同一個窗口可在開始前接受緩衝，但已超過結束位置的請求會直接拒絕。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L393)。

### F032 資料驅動的動作階段與優先順序

**實作狀態**　遊戲已接入。

角色的 ActionSettings 將一招拆成多個 Phase，各自指定動畫、播放範圍、移動參數與結束條件。控制器讀取目前規則列表，依 JSON 排列順序嘗試，第一個成功開始或被接受為緩衝的規則會結束本幀分派。非排他通常狀態使用 freeTransitions，排他狀態使用自己的 transitions。

資料在 `lucian.json.actions`、freeTransitions 與 phaseDefaults。Phase 可等動畫、時間、輸入、接地、Hold 或慢動作完成；目前合法組合仍由驗證器限制。新增資料只能表達已有的動作機制，不能藉新增一列就產生沒有 C++ 開始與更新流程的新技能。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L339)。

### F033 攻擊判定事件窗口

**實作狀態**　遊戲已接入。

EmitActionEvent 對 HitboxOn 啟用劍判定，HitboxOff 關閉窗口；一般攻擊會確認目前為有效攻擊階段、空中動作分類與接地條件。事件派發可使用階段或素材時間，單幀跨過多個事件時按順序處理。劍另保留本幀曾開啟窗口的旗標，避免同幀開關後完全遺失一次幾何判定。

事件在各動作 events，A/B 目前為 Main 的 20% 至 65%。取消、收招、落地、預覽或死亡會主動關閉判定，不必等待 HitboxOff。這個機制確保窗口生命週期，仍以當幀劍姿勢提交碰撞，沒有因此重建整段揮劍的連續軌跡。

主要實作見 [LucianAction_AnimationEvents.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp#L58)。

### F034 沿劍身建立攻擊膠囊

**實作狀態**　遊戲已接入。

LucianSword 初始化刀刃兩端的模型座標，TryGetAttackCollider 以本幀劍的世界行列轉成兩端位置，半徑再乘角色最大縮放軸。LucianCharacter 在裝備掛接更新後把膠囊同步到 Attack Collider，同時附上目前動作或蓄力等級的攻擊資料。

半徑由 `actions.<動作>.attackHitboxRadius` 或 actionDefaults 指定，刀身端點與素材綁定。未到攻擊窗口、劍姿勢尚無效，或精準反擊隱藏原劍時會停用。此膠囊描述目前刀身的位置與厚度，沒有將前一幀刀尖到本幀刀尖另作完整近戰 Sweep，快速揮動效果仍需遊戲內檢驗。

主要實作見 [LucianSword.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L166)。

### F035 近戰命中去重與旋轉重置

**實作狀態**　遊戲已接入。

LucianCharacter::OnCollision 以 ActionInstanceId 判斷是否已換招，換招時清空已命中物件 ID。敵人符合 Attack 對 Hurt、存活及敵我條件後，若 ID 已存在便略過；通過遮擋檢查才加入並呼叫 TakeHit。避免一段持續重疊每幀重複扣血。

SpinAttack 在跨過整圈邊界時清空同一份命中清單，讓每圈能重新命中。旋轉圈數及階段時間在 SpinAttack.phases。這套依動作或整圈計數，每個 HitboxOn 不會必然自動新增一次命中配額；若大幀時間跨越多圈，程式也沒有補送每一圈的所有歷史命中。 所以每圈命中配額與每幀實際幾何接觸仍是不同層次的條件。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L976)。

### F036 近戰牆壁遮擋檢查

**實作狀態**　遊戲已接入。

劍膠囊與敵人的 Hurt 重疊後，角色仍會從玩家位置到目標判定中心建立線段，將起點高度設為目標中心高度，再呼叫 RaycastStage。若地形在終點之前相交，就略過此次傷害及命中紀錄，避免膠囊伸到牆另一側便直接扣血。

此行為在近戰 OnCollision 固定執行，使用目前場景地形快取，沒有獨立可調的「穿牆攻擊」開關。它是攻擊生效前的可達性近似，檢查線段從角色本體出發，沒有完整模擬刀身沿途掃掠。精準反擊另在挑選範圍目標時做自己的遮擋檢查，見 F044。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L998)。

### F037 體力、傷害與死亡通知

**實作狀態**　遊戲已接入。

CharacterBase 集中持有 MaxHealth 與 Health，初始化時將最大體力限制為至少 1 並補滿。TakeHit 先拒絕已死亡或無效攻擊，判斷此擊是否存活、執行受擊反應，再扣血且不低於 0；有效命中通知 HitListener，致死時呼叫派生角色的 OnDeath。

玩家最大體力在 lucian.json.maxHealth，敵人各自讀其設定，攻擊傷害在 AttackSettings。基底只決定數值與通知，玩家死亡演出及敵人移除由各角色實作。IsAlive 還要求物件 Active，所以停用物件亦會失去正常受擊資格。此處沒有自動回血、護甲或暴擊公式。 致死命中同樣送出有效命中通知，外部攝影機震動也可接收最後一擊。

主要實作見 [CharacterBase.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.cpp#L41)。

### F038 敵我與中立陣營識別

**實作狀態**　遊戲已接入。

CharacterBase 的 IsEnemyOf 依 CharacterFaction 比較雙方所屬，任何一方 Neutral 都不敵對，不同非中立陣營才互相敵對。玩家的近戰碰撞、鎖定候選與精準反擊挑選目標會呼叫此判定，敵人也據此確認追蹤對象是否仍有效。

所屬由角色建立方式決定，沒有在每次受擊時依模型或鍵盤操作推斷。要注意 TakeHit 本身接受 HitInfo，沒有攻擊者參數，敵我過濾責任位於提交命中的呼叫端；直接呼叫 TakeHit 的程式仍可指定傷害。因此這是共用陣營機制並已接入遊戲，不等同全域所有傷害來源都自動安全過濾。

主要實作見 [CharacterBase.h](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.h#L18)。

### F039 輕擊模型晃動

**實作狀態**　遊戲已接入。

Attack.Strength 為 Light 時，CharacterBase 保存水平命中方向、ShakeDistance 與 ShakeSeconds。UpdateHitReaction 遞減剩餘時間，GetHitModelWorld 以衰減正弦波建立暫時位移，再與模型世界行列相乘。表現出短促受擊震動，同時保留角色物理位置。

數值由攻擊側 attack.shakeDistance、shakeSeconds 設定，玩家 A、空中輕攻擊等使用 Light。模型晃動不移動 Transform 或碰撞體，也不觸發 Lucian 的擊退動作中斷，原先動作與輸入緩衝可繼續。多次輕擊會以最新的參數重設這段晃動，並非疊加無限外力。 它只改繪製時的行列，因此不會把正在執行的碰撞查詢位置來回震動。

主要實作見 [CharacterBase.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.cpp#L60)。

### F040 中擊擊退與重擊擊飛

**實作狀態**　遊戲已接入。

Medium 與 Heavy 受擊會先停止輕擊晃動，以命中時的水平單位方向乘 KnockbackSpeed 建立外力；Heavy 再加 LaunchSpeed 作為垂直速度。CharacterMovementComponent 保留這段擊退及時間，透過正常地形解算移動，新的外力會替換前一筆。

設定由攻擊的 strength、knockbackSpeed、knockbackSeconds、launchSpeed 提供。Lucian 的 ApplyHitReaction 會對這兩種強度呼叫 OnKnockback，清理目前動作、預輸入及先行顯示，擊退有效期間拒絕新動作。角色仍可能被牆或地面擋住，因此參數速度不保證形成相同的最終位移。 擊退期間仍執行重力與接地，受擊硬直結束也不代表角色一定已回到地面。

主要實作見 [CharacterBase.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.cpp#L78)。

### F041 閃避期間受傷判定停用

**實作狀態**　遊戲已接入。

UpdateCombatColliders 每幀依正式 ActionState 更新 Hurt 膠囊的啟用狀態。DashForward、DashBackward、JustEvade 及 JustEvadeAttack 都會關閉 Hurt；死亡或動畫預覽也不提交正常受傷判定。Body 判定則維持自己的用途，所以閃避仍會被地形與其他身體阻擋。

此處依整個動作狀態判斷，沒有額外讀取前幾幀或後幾幀的無敵窗口設定。它可阻止透過 Hurt 碰撞進來的正常命中，但不替 TakeHit 增加通用無敵判斷，程式直接呼叫 TakeHit 仍有不同語意。精準迴避感測器是另一個 Collider，見 F042。 結束這些狀態後，下一次同步會依新動作重新啟用可用的 Hurt 判定。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L927)。

### F042 精準迴避感測與成功判定

**實作狀態**　遊戲已接入。

角色另持有 Sensor 球體，中心取移動膠囊兩端的中點，半徑為角色膠囊半徑乘 justEvade.radiusScale，僅在前閃或後閃中啟用。ResolveCollisions 接受敵對 Attack 接觸並提高通知優先序，OnTriggerEnter 以本次 ActionInstanceId 去重，成功後通知動作控制器。

目前 `justEvade.radiusScale` 為 1，成功提示時間為 1 秒。觸發使用敵方攻擊與感測球的空間接觸，沒有另設閃避起手數幀的「完美時間窗」。同一次閃避碰到多發攻擊只啟動一次成功演出；Sensor 的球形範圍也不完全等同角色 Hurt 膠囊。 感測器不需要真的扣到玩家體力，成功判定與正常受傷流程在碰撞用途上分開。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L963)。

### F043 精準迴避慢動作

**實作狀態**　遊戲已接入。

NotifyJustEvade 保存成功要求並設定慢動作剩餘秒數。下一輪輸入分派透過 JustEvadeSucceeded 規則開始 JustEvade，該階段依剩餘實時間進度旋轉並結束。Game 讀取玩家提供的時間倍率，將世界物件、子彈及相關遊戲更新乘以倍率，UI 與攝影機仍使用實時間。

目前 `justEvade.slowTimeScale` 為 0.2、slowSeconds 為 0.8。倒數由 realDeltaTime 減少，避免減速後連自身持續時間一起拉長。進入反擊、死亡或勝利等出口可停止剩餘慢動作。它沒有同步調整音效播放速度，也不代表程式所有系統的時鐘都一律縮放。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L234)，世界時間縮放見 [Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L338)，實時間倒數見 [LucianActionController.h](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.h#L63)。

### F044 精準迴避後的升空範圍反擊

**實作狀態**　遊戲已接入。

JustEvade 期間按下輕攻擊可開始 JustEvadeAttack，開始時停止慢動作，挑選半徑、垂直距離內的敵人並檢查地形遮擋。保存目標 ID，讓玩家與目標升空，隱藏原劍並播放分身劍演出。事件 JustEvadeAreaHit 逐次找回存活敵人並直接呼叫 TakeHit，結束時清除升空及分身狀態。

目前範圍半徑 3、垂直範圍 2、上升 5，動作長 2 秒，在 0.1、0.5、0.9、1.3、1.7 秒各造成傷害 5。候選在起招時選定，後續命中不重新檢查範圍或牆面。分身劍負責顯示，實際傷害由這份範圍事件決定。 每次事件都會重新確認保存的物件仍存在，敵人已死亡時就略過該次傷害。

主要實作見 [LucianAction_JustEvadeAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_JustEvadeAttack.cpp#L11)。

# 第 3 章　劍與無人機

本章對應F045至F056，共12個原盤點索引，快照為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。只核對程式實作，未執行遊戲。

## 系統概觀

LucianCharacter直接持有LucianSword與LucianDrone。角色完成動作、移動、動畫、IK及晃動後，把世界位置、骨骼姿勢、模式與瞄準點交給裝備。裝備只處理自身姿勢與射擊；劍的攻擊開關由動作事件控制，命中傷害則由角色與碰撞系統完成。

主要順序為角色姿勢完成 → 計算鎖定或自由瞄準 → 更新子機與劍 → 同步劍判定 → 更新子機射擊。這個順序使視覺、碰撞與槍口使用同一幀資料。

**跨章關聯** 第2章處理命中規則，第4章供應鎖定點，第7章供應骨骼姿勢，第9章負責刀光，第10章處理彈道碰撞。

**盤點修正** F051須區分3D攝影機視線與2D角色／輸入方向。F056包含已接入的抓握身體慣性晃動，沿用原索引不新增編號。README早期段落的子機射擊與PodHold未實作敘述已過時。一般／戰鬥持劍模式也不能視為敵人AI的交戰狀態判定。

## 功能說明

### F045 劍掛接到右手骨骼

**實作狀態** 遊戲已接入。

**用途與觸發** 角色進入 Combat 模式時，劍跟隨右手，讓揮刀外觀與動畫姿勢一致。LucianSword.Initialize 查找 Hand.R 及 Chest，缺少必要節點便初始化失敗，不依賴匯入後固定骨骼序號。

**流程與設定** LucianCharacter 在動畫取樣、IK及晃動完成後，把當前 Hand.R 模型空間行列交給 Sword.Update。劍先套用 sword.gripPosition、gripRotationDegrees 與素材縮放，再乘角色世界行列，得到繪製與攻擊判定共用的姿勢。

**關聯與限制** 偏移在 assets/settings/lucian.json。劍使用靜態模型，透過骨骼掛接移動；揮刀傷害仍須由事件開啟判定，僅掛到手上不產生命中。分身劍演出可暫時隱藏原劍。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianSword.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L91)。

### F046 劍背負掛接與平滑收回

**實作狀態** 遊戲已接入。

**用途與觸發** Normal 模式使用 Chest 掛接點，讓劍回到背部。從 Combat 返回時，會保留最後握持姿勢作為收回起點，避免手上與背部位置直接跳換。

**流程與設定** Sword.Update 以 sword.backPosition、backRotationDegrees 建立目標背負姿勢，將目前與目標行列分解為位置、旋轉、縮放。位置及縮放使用 Lerp，旋轉使用 Slerp，再以 BackFollowSpeed 的指數比例追近。首次初始化直接建立有效背負姿勢。

**關聯與限制** 數值位於 lucian.json.sword，角色世界變換最後才套入。此收回是裝備姿勢平滑，不等同 AttackA／B 的收招動畫；收招仍可維持 Combat，待機逾時後才由模式切換決定背負。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianSword.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L108)。

### F047 一般與戰鬥持劍模式

**實作狀態** 遊戲已接入。

**用途與觸發** LucianCharacter 保存 Mode.Normal／Combat，獨立於走路、跳躍或攻擊動作狀態。進入劍攻擊會切成 Combat，裝備依 IsCombatModeActive 選右手或背部；角色移動或跳躍會保留模式。

**流程與設定** SetMode 重設戰鬥待機計時。角色接地且沒有移動時，Combat 顯示 CombatIdle；持續達 actions.CombatIdle.timeoutSeconds 後回 Normal，設定快照為3秒。移動、空中或其他動作使這段待機計時重新開始。

**關聯與限制** 這個模式控制待機顯示與持劍位置，尚無依所有敵人追蹤狀態統計交戰狀態的接線。不能用拔刀模式推定敵人已發現玩家，也不涉及武器種類切換。

**主要實作** [Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L590)、[Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L338)。

### F048 無人機位置平滑跟隨

**實作狀態** 遊戲已接入。

**用途與觸發** 一般3D狀態中，無人機保持角色旁的指定位置，隨移動與轉向平滑跟隨。LucianCharacter.UpdateWeapons 傳入角色位置與動作控制器的 FollowYaw，避免旋轉攻擊使無人機被迫繞圈。

**流程與設定** Drone.Update 先把 drone.offset 依角色跟隨角旋轉，加入角色位置；UpdatePose 再以 FollowSpeed 的指數比例 Lerp 現有位置。第一次收到姿勢時直接到位，同時依模型尺寸與 DisplayDiameter 正規化大小。

**關聯與限制** 參數位於 lucian.json.drone。PodHold 走手部靠近分支，SideAxis／TopDown2D 走平面軌道分支。一般跟隨未對無人機本體做完整環境避障，射擊前只另外檢查發射口。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L120)。

### F049 無人機方向平滑與上下瞄準

**實作狀態** 遊戲已接入。

**用途與觸發** 無人機跟隨、2D定位或抓握更新都會進入 UpdatePose，依跟隨方向或指定瞄準點調整朝向，避免轉身時立即跳角。

**流程與設定** 沒有瞄準點時採角色朝向加模型正面補正；有瞄準點時用水平距離及高度差求 yaw 和俯仰效果。素材正面是局部+X，上下指向以局部Z旋轉表達，yaw差使用 remainder 取最短角，再以 RotationSpeed 指數補間。

**關聯與限制** drone.rotationSpeed 在 lucian.json。這個旋轉會影響發射口座標，但 Fire 有瞄準點時直接用發射口至該點決定彈道，因此畫面轉頭尚未追完並不會強制讓子彈沿舊朝向射出。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L185)。

### F050 無人機瞄準鎖定敵人

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家已有有效鎖定目標時，UpdateWeapons 先取得 GetLockOnTargetPosition，作為無人機共同瞄準點。3D相機是否因鎖定轉動，與這個子機瞄準是不同入口。

**流程與設定** Drone.UpdatePose 朝瞄準點調整外觀；Fire 從換算後的 muzzle 指向同一點生成方向。2D狀態還會把敵人方向投影到移動平面，決定無人機應繞到角色哪一側，射擊仍指向目標實際空間位置。

**關聯與限制** 目標取得與距離設定來自 lucian.json.lockOn；位置通常使用敵人的 Hurt 中心。此處直接取當前位置，沒有預測移動敵人的提前量。鎖定本身不做遮牆篩選，彈道碰撞才會阻止穿過地形。

**主要實作** [Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L1045)。

### F051 未鎖定時的3D視線與2D方向瞄準

**實作狀態** 遊戲已接入，需修正原盤點的3D瞄準描述。

**用途與觸發** 沒有鎖定目標時，3D依攝影機視線瞄準；SideAxis或TopDown2D則使用角色前方或 PodAim 的平面方向。這是原盤點需要更正的地方，3D一般情況不能概括為依角色前方。

**流程與設定** 3D從 Camera 位置沿 Target方向建立射線；2D從子機軌道中心沿輸入方向建立射線。長度使用 drone.shooting.aimRayDistance，同時查詢地形及敵人Hurt圓柱，取較近的交點作瞄準點，最後從實際槍口射向該點。

**關聯與限制** 這可處理鏡頭與槍口偏移，但未使用敵人移動預測；未鎖定射線的敵人查詢目前只處理有效 Hurt Cylinder。沒有有效相機時才可能退回子機自身朝向。

**主要實作** [Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L1045)。

### F052 2D平面子機繞行與瞄準

**實作狀態** 遊戲已接入。

**用途與觸發** SideAxis及TopDown2D下，無人機依可操作的2D方向繞角色定位，玩家可透過 PodAim 指向不同射擊方向；已鎖定時優先使用敵人方向。

**流程與設定** 角色端建立 planeRight、planeUp與planeNormal，把方向投影至平面。Drone.Update2D 依有號角度補間軌道方向，再乘 orbitDistance2D，加入角色位置及 orbitHeight2D。它使用角度補間，避免位置直線內插時軌道半徑縮小。

**關聯與限制** 參數位於 lucian.json.drone。SideAxis 使用指定移動軸及世界上方向，TopDown使用水平平面與鏡頭水平右方向。Rail未使用此2D分支；PodHold期間則以抓手流程優先。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L157)。

### F053 持續射擊開關與間隔

**實作狀態** 遊戲已接入。

**用途與觸發** 角色可操作時，PodFireToggle 按下會呼叫 TryToggleContinuousFire，切換無人機自持的連射狀態。角色動作與射擊開關分開，可在允許操作的移動、攻擊或空中狀態持續射擊。

**流程與設定** 每幀完成裝備位置與瞄準後，UpdateShooting 以遊戲時間扣倒數，開啟且倒數到零才 Fire。下一次倒數加上 intervalSeconds，保留正常時間餘數；單次更新最多發射一發，長暫停後不補射大量子彈。

**關聯與限制** drone.shooting.intervalSeconds 在 lucian.json，快照為0.1秒。死亡與勝利會停止射擊，動畫預覽或操作停用時不推進此入口。Program另有空入口，並未因一般連射完成而實作。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L249)。

### F054 無人機子彈建立與生命週期

**實作狀態** 遊戲已接入。

**用途與觸發** Fire 在資源與姿勢有效時，建立 DroneProjectile，使用當前發射口位置、瞄準方向、速度、壽命及Attack設定，再交由ObjectManager加入世界。共享球模型與Shader在無人機初始化時先準備，射擊當下不重建GPU資源。

**流程與設定** projectileSpeed、projectileLifetimeSeconds、projectileRadius、Diffuse與Emission及攻擊資料位於 lucian.json.drone.shooting。子彈每幀提交移動路徑Sweep，與地形及敵人Hurt比較，命中時扣血、播放DroneHit並要求移除，壽命到期也移除。

**關聯與限制** DroneProjectile與敵方BulletManager使用不同管理及繪製路徑。它是直線彈，生成後沒有追蹤鎖定敵人或持續修正方向。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L220)、[Source/Object/Projectile/DroneProjectile.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Projectile/DroneProjectile.cpp#L45)。

### F055 發射口防隔牆生成

**實作狀態** 遊戲已接入。

**用途與觸發** 無人機貼牆時，模型的槍口偏移可能越過牆面；Fire 在建立彈體前，先檢查子機中心至槍口的線段，避免子彈直接出生於另一側。

**流程與設定** muzzleOffset 先依無人機當前旋轉轉成世界偏移，產生muzzle，再使用CollisionSystem.RaycastStage。若命中任一地形，當次Fire直接返回，不新增子彈及發射音效。發射口偏移位於 lucian.json.drone.shooting。

**關聯與限制** 這個保護只處理生成前的短線段；飛行中的地形阻擋及最近命中由DroneProjectile的Sweep處理。無人機位置本身未因此被推出牆外；本次發射被拒絕時，連射計時仍照原間隔排下一次嘗試。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L220)。

### F056 空中抓子機、緩降與放手

**實作狀態** 遊戲已接入。

**用途與觸發** freeTransitions 在空中持續按跳躍達holdSeconds後，開始PodHold並播放AirFloat。Drone.UpdateGrab朝每幀左手位置移動，進入grabDistance後固定貼手；到手前仍維持原空中下落。

**流程與設定** 到手後ApplyPodHoldMovement限制下降速度至phase.fallSpeed，水平速度改用actions.PodHold.maxSpeed並逐漸轉向。鬆開跳躍、接地或中重擊中斷會結束。設定分散於lucian.json的PodHold、drone.grabSpeed／grabDistance／handOffset及podHoldSway。

**關聯與限制** 到手時還依水平速度變化產生以左手為支點的身體晃動，限幅並衰減。這是實際已接入的抓握緩降，README部分舊段仍寫待實作；沒有看到Pod推進跳躍。

**主要實作** [Source/Object/Character/Lucian/Action/LucianAction_PodHold.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_PodHold.cpp#L12)、[Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L423)。

# 第 4 章　鎖定目標

本章對應F057至F065，共9個原盤點索引，程式碼快照為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。以下以靜態程式核對為準，未執行遊戲驗證。

## 系統概觀

LucianLockOn由LucianCharacter持有，觀察角色與ObjectManager，僅保存目標ID。它負責候選、取得、維持、換敵與失效處理；相機、無人機和HUD都各自查詢這份結果。

主要流程為輸入切換或換敵 → 篩選角色與距離 → 依Camera前方方向排序 → 保存ID → 每幀重新確認有效性。新目標用取得距離，現有目標用較大的保持距離。

**跨章關聯** 第3章以鎖定點瞄準子機，第6章根據目標構圖，第12章顯示候選與鎖定框。陣營、存活及Hurt形狀由角色和碰撞章提供。

**盤點修正** 原F060的較近應精確理解為攝影機至目標瞄準點距離。候選檢查沒有遮蔽物測試、完整畫面內判斷或獨立IsActive條件。左右換敵的常規輸入僅接於Free3D；SideAxis及TopDown2D可鎖定，但不能由此推定它們也有同樣換敵操作。

## 功能說明

### F057 鎖定與解除鎖定

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家可操作且存活時，LockOn按下會進入TryToggleLockOn。LucianLockOn.Toggle已有TargetId便清除，否則呼叫SelectTarget挑選候選；找到目標才回報操作成功，空集合時維持未鎖定。

**流程與設定** LucianLockOn只保存目標物件ID，查詢時再向ObjectManager尋找，不長期持有敵人的生命週期。CameraReset也會直接清除鎖定，死亡時同樣清除；角色UpdateLockOn則每幀檢查原目標有效性。

**關聯與限制** acquireDistance等參數位於lucian.json.lockOn。鎖定資料供相機、子機與HUD共同使用，但只有Free3D加適當Orbit相機才採3D鎖定運鏡；SideAxis與TopDown2D仍可保留瞄準，Rail不接受候選。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L55)、[Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L712)。

### F058 候選敵人的條件篩選

**實作狀態** 遊戲已接入。

**用途與觸發** 初次鎖定、查詢候選框、換目標及原目標維護都共用IsCandidate。玩家與目標必須存活、雙方是敵對陣營，且玩家移動模式須為Free3D、SideAxis或TopDown2D。

**流程與設定** 距離以玩家與敵人的Transform位置計算。新候選使用AcquireDistance，原鎖定目標可保留至ReleaseDistance，因此兩個距離形成取得與保持的緩衝區；快照分別為20及25。參數位於lucian.json.lockOn。

**關聯與限制** SelectTarget後續另要求目標位於攝影機前半空間。這裡未以關卡遮蔽物或完整視錐判斷可見性，也沒有獨立的IsActive檢查，因此不能把候選條件描述成所有畫面可見且啟用的敵人。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L78)。

### F059 以畫面中央方向優先選敵

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家初次鎖定或查詢未鎖定候選時，SelectTarget使用switchDirection等於零的選法，優先選擇最接近鏡頭注視方向的敵人，讓鎖定結果貼近玩家正在看的位置。

**流程與設定** 程式從Camera位置朝敵人瞄準點建立單位方向，與Camera前向做內積作CenterScore。分數不大於零的候選先排除，剩餘取最大分數。這個幾何排序沒有額外權重設定，距離上限仍由lockOn設定提供。

**關聯與限制** 分數描述視線夾角，沒有投影成畫面像素後計算中心距離，也未要求落在FOV範圍，因此前半空間但畫面外的敵人仍可能被選到。HUD是否畫出候選框由投影顯示流程決定。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L108)。

### F060 同方向候選的距離優先

**實作狀態** 遊戲已接入，需補正原盤點的距離基準。

**用途與觸發** 在F059的候選中央分數完全相同時，程式使用距離作第二排序，優先選較靠近攝影機的瞄準點，使同方向重疊敵人的取得有明確結果。

**流程與設定** 候選建立時保存CameraDistance，其來源是GetLockOnPosition減Camera.GetPosition的長度。max_element的比較先看CenterScore，只有浮點值直接相等才比較CameraDistance。此排序規則寫在SelectTarget，未另外提供平手容許角或距離權重。

**關聯與限制** 原盤點的較近容易被誤解為距離玩家較近，這裡應精確寫成距離攝影機瞄準起點較近。玩家距離仍用於AcquireDistance篩選；即使兩名敵人角度非常接近，只要分數不同仍由角度優先。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L172)。

### F061 左右切換鎖定目標

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家已有鎖定且處於Free3D時，J／L對應的切換訊號或手把右搖桿水平跨過門檻，會透過TryChangeLockOnTarget要求上一個或下一個候選。輸入由角色的獨立操作流程分派。

**流程與設定** InputActions.GetLockTargetSwitchDirection先看按鍵Pressed，再比較右搖桿當前與上一幀X值；只有跨過SwitchStickDeadZone才回傳方向，持續推住不每幀連切。LucianLockOn.ChangeTarget重新建立候選，取得新的ID才更新。

**關聯與限制** 門檻位於lucian.json.lockOn.switchStickDeadZone，快照為0.5。2D模式目前一般輸入分派不執行左右換敵，右搖桿改供子機瞄準；直接API能力不等於每個模式都有相同按鍵接線。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L66)、[Source/Input/InputActions.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L319)。

### F062 目標列表邊界循環

**實作狀態** 遊戲已接入。

**用途與觸發** F061要求換目標時，候選依攝影機相對水平角排序；目前在最右側再向右會回到最左側，最左側向左則回到最右側，避免切換遇到列表端點後沒有反應。

**流程與設定** HorizontalAngle由方向在Camera右向與前向的投影計算atan2，角度相同時依ID排序。找到目前目標的索引後，以模數計算nextIndex或previousIndex，再交回ChangeTarget。若目前ID不在候選中，改用中央優先重新取得。

**關聯與限制** 循環行為寫死於SelectTarget，沒有獨立開關。候選只有一名時結果仍是原ID，ChangeTarget回報未改變；候選每次重新收集，敵人移動可能改變左右順序，沒有保存固定編號列表。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L184)。

### F063 超出保持範圍自動解鎖

**實作狀態** 遊戲已接入。

**用途與觸發** 每幀UpdateLockOn呼叫LucianLockOn.Update。GetTargetPosition找不到符合ReleaseDistance及其他候選條件的原目標時，控制器才處理失效，避免玩家離敵人過遠仍永久鎖住。

**流程與設定** 目標若仍存在且存活，Update直接Clear；這包括距離超限、陣營或玩家模式不再合條件。取得距離與保持距離分開讀自lucian.json.lockOn，角色得知目標過期後也清除動作先行輸入，避免保留舊目標環境下的接續。

**關聯與限制** 因距離離開而失效時不自動挑另一敵人，自動補選只針對目標死亡或移除。目標只是移到鏡頭後方時，GetTargetPosition仍可成立，沒有每幀以Camera前向強制解除的規則。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L37)、[Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L758)。

### F064 目標死亡或移除後自動補選

**實作狀態** 遊戲已接入。

**用途與觸發** 原鎖定ID無法提供有效位置，且ObjectManager已找不到該物件或目標已死亡時，LucianLockOn.Update會重新呼叫SelectTarget，不要求玩家再次按下鎖定鍵。

**流程與設定** 補選使用目前遊戲Camera、AcquireDistance及中央方向排序；找不到候選便把TargetId設為零。這與F063的距離失效分支明確區分。角色端會清理先行輸入，HUD下一次更新可依新ID重新播放鎖定框變化。

**關聯與限制** 新目標可與原目標位於不同方向，只要符合當下條件便可選入，未看到以死者附近距離或原始鎖定群組為準的限制。補選需要有效Camera，且仍不做遮蔽物視線測試；本說明未宣稱實際遊戲已驗證切換手感。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L37)。

### F065 以敵人受傷中心瞄準

**實作狀態** 遊戲已接入。

**用途與觸發** 候選排序、目前目標查詢、子機射擊與鎖定UI都經GetLockOnPosition取得目標位置，使各使用端有共同的瞄準基準，避免直接對地面Transform原點瞄準腳底。

**流程與設定** 函式走訪敵人的Colliders，返回第一個啟用且kind為Hurt的形狀中心；沒有符合者則使用Movement膠囊兩端中點。此基準寫於LucianLockOn.cpp，實際Hurt尺寸由敵人角色資料與碰撞同步決定。

**關聯與限制** 它取第一個有效Hurt，沒有依頭、胸等部位評分，也未提供玩家選擇弱點或子部位的介面。若角色有多個Hurt，容器順序會影響瞄準點；這個空間點與HUD投影後是否在螢幕可顯示範圍仍分開判斷。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L18)。

# 第五章 敵人與敵方攻擊

本章對應 F066 至 F086，固定檢查版本為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。結論均為靜態程式碼核對，沒有執行遊戲驗證操作與視覺品質。

## 系統概觀與主要流程

近戰及遠距離機器人共用 EnemyRobotBase 的模型、動畫、體力、受擊與死亡處理。AI 控制器選擇下一個行為，ActionController 判斷能否開始並執行，移動元件處理地形，動畫事件觸發射擊與死亡收尾。近戰另外持有放電球、電弧與地面警告，遠距離把生成的子彈交給 BulletManager。

正常每幀依序推進動畫與通知、選擇 AI 行為、執行動作及地形移動、同步 Body/Hurt。受控升空時暫停一般 AI，改走升空移動。共用受傷規則見第二章，碰撞與推擠見第十章，粒子及音效見第九章與第十三章。

## 本章盤點界線

敵人取得場景建立時指定的玩家。近戰的繞障僅使用前方與左右候選方向探測。Run、WalkBack 等底層動作能力的存在，不能直接推導近戰 AI 會自主選用它們。以下保留原始功能編號，將更精確的限制寫在各項內。

### F066 近戰機器人敵人

**實作狀態**　遊戲已接入。

**用途與行為**　提供會接近玩家並以蓄電放電攻擊的具體敵人類型。其模型、電極特效與攻擊規則均已接上共用的敵人生命週期。

**觸發與處理流程**　建立 EnemyRobotMelee 後，由 EnemyRobotBase::Initialize 載入體力、移動、動畫及模型，再建立額外球形攻擊判定。每幀先選 AI 行為，再由動作控制器執行移動與放電。

**設定與關聯**　數值來自 assets/settings/enemy_robot.json，動畫來自 enemy_robot_animations.json；地面預警物件由場景建立端掛接。

**界線與限制**　名稱中的近戰目前對應周圍放電，沒有近戰連段或武器揮擊。它與遠距離機器人共用基底，但使用自己的 AI 及攻擊控制器。

**主要實作**　[EnemyRobotMelee.cpp 第 29 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L29)。

### F067 遠距離機器人敵人

**實作狀態**　遊戲已接入。

**用途與行為**　提供會保持射擊距離並向玩家發射球形彈幕的敵人類型，包含接近、後退、瞄準及射擊週期。

**觸發與處理流程**　EnemyRobotRanged::InitializeVariant 讀取射擊設定，依 pattern 名稱取得彈幕規則，再向 BulletManager 確認外觀名稱。初始化成功後，AI 選動作，動畫 Shoot 事件才真正產生子彈。

**設定與關聯**　設定分散於 enemy_robot_ranged.json、bullet_patterns.json 及 bullet_styles.json；動畫素材與通知仍使用共通敵人動畫檔。

**界線與限制**　任一彈幕或外觀名稱無效會導致此敵人建立失敗。射出的子彈交由 BulletManager 獨立更新，敵人本體並不逐顆持有。

**主要實作**　[EnemyRobotRanged.cpp 第 20 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotRanged.cpp#L20)。

### F068 依偵測距離追蹤指定玩家

**實作狀態**　遊戲已接入。

**用途與行為**　以指定玩家的存活、陣營及偵測範圍，控制新的追蹤與後續攻擊要求，避免失效目標繼續建立一般行為。

**觸發與處理流程**　FindTargetPosition 先鎖定建立時收到的 weak_ptr。一般選擇流程將水平距離和 Walk.DetectionRange 比較，超範圍時要求 Idle；遠距離 AI 也清除轉向目標及剩餘波數。

**設定與關聯**　範圍由各敵人設定檔 actions.Walk 的 detectionRange 決定，生死與陣營由 CharacterBase 提供。

**界線與限制**　盤點修正。沒有多目標搜尋、一般視野錐或發現時的遮擋檢查。已開始的放電會先略過範圍判斷，Shoot 也可拒絕 Idle 要求，仍依自己的完成或中斷規則結束。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 234 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L234)；[EnemyRobotRangedAIController.cpp 第 21 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.cpp#L21)。

### F069 接近目標與停止距離

**實作狀態**　遊戲已接入。

**用途與行為**　讓敵人往目標移動並停在設定距離，減少貼住玩家或單幀移動穿過停止位置的現象。

**觸發與處理流程**　近戰 AI 用 CanApproach 比較目前距離與 StopDistance。共用 CalculateMoveVelocity 計算朝向目標的水平速度，將速度限制為當幀最多抵達停止距離，實際移動再交給地形解算。

**設定與關聯**　MaxSpeed、StopDistance、DetectionRange 來自對應動作設定；遠距離敵人另有 AttackRange 與 RetreatDistance 決定保持射擊區間。

**界線與限制**　使用明確移動方向繞障時不套用目標停止距離。敵人行動層支援 Run、WalkBack，但近戰 AI 一般以 Walk 主動接近。

**主要實作**　[EnemyRobotActionControllerBase.cpp 第 152 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.cpp#L152)。

### F070 敵人朝向目標的旋轉

**實作狀態**　遊戲已接入。

**用途與行為**　讓走路、待機或射擊中的敵人逐漸面向玩家，並使實際射擊方向使用模型當下的朝向。

**觸發與處理流程**　移動時 CalculateMoveVelocity 呼叫 RotateToward，待機及射擊時 UpdateState 呼叫 FaceMoveTarget。目標 Yaw 由水平向量計算，用 remainder 取得最短角差，再依每幀最大旋轉角限制變化。

**設定與關聯**　各動作的 TurnSpeed 控制角速度。遠距離射擊的 AimTolerance 另外判斷方向是否已足夠接近，之後才允許開始射擊。

**界線與限制**　垂直方向不參與本體朝向；速度為零時保持原方向。固定第一波方向的彈幕會在後續波移除轉向目標。

**主要實作**　[EnemyRobotActionControllerBase.cpp 第 188 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.cpp#L188)。

### F071 近戰敵人的牆壁阻擋偵測

**實作狀態**　遊戲已接入。

**用途與行為**　在選定移動方向前，預先檢查角色沿該方向能走多少，作為繞障與卡住處理的依據。

**觸發與處理流程**　CanMove 以 ProbeDistance 建立測試位移，再呼叫移動元件 ConstrainBodyPush。允許位移與要求位移的水平差超過 ProgressDistance，就認為牆壁阻擋，並把結果交給 UpdateWallApproach。

**設定與關聯**　ProbeDistance、ProgressDistance 與 WallApproachSeconds 由 enemy_robot.json 的 meleeAI 設定。實際牆壁形狀沿用共用地形碰撞資料。

**界線與限制**　這是局部前方探測，沒有產生全域路線。偵測到牆壁後仍可先繼續朝牆走指定秒數，之後才開始候選方向繞障。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 34 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L34)。

### F072 左右候選方向繞障

**實作狀態**　遊戲已接入。

**用途與行為**　讓近戰敵人在正面方向不可行時，嘗試斜向走出障礙邊緣，提供局部的路徑修正。

**觸發與處理流程**　UpdateMovement 把朝向玩家的水平向量，依 CandidateAngleDegrees 分別向兩側旋轉，依固定順序呼叫 CanMove。第一個可行方向成為 m_DetourDirection；兩邊都不可行就回到 Idle。

**設定與關聯**　候選角度及持續秒數寫在 meleeAI。碰撞、可落腳表面的判斷與直線接近共用，沒有額外導航資料。

**界線與限制**　盤點修正。這套能力是左右候選方向的局部繞障，沒有 NavMesh、A* 或繞過大型複雜地形的全域保證。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L191)。

### F073 繞障方向保持

**實作狀態**　遊戲已接入。

**用途與行為**　在成功找到側向通道後維持一段時間，減少每幀重新選左右造成搖擺。

**觸發與處理流程**　取得候選方向時保存 m_DetourDirection，並把 m_DirectionRemaining 設為 DirectionHoldSeconds。之後每幀先倒數，只要剩餘時間仍大於零且同方向 CanMove 成立，就繼續使用它。

**設定與關聯**　數值由 enemy_robot.json 的 meleeAI.directionHoldSeconds 決定；方向不可行或保持時間用完後，再重新判斷直線追蹤與其他候選。

**界線與限制**　保持的是世界水平向量，期間不持續追著玩家轉動該向量。受擊、放電、落下或重設 AI 時，部分偵測計時會重新建立。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L191)。

### F074 移動進度與卡住偵測

**實作狀態**　遊戲已接入。

**用途與行為**　判斷敵人看似持續移動，實際位置卻沒有足夠進展的情況，避免無限停在障礙旁執行相同行為。

**觸發與處理流程**　UpdateStuck 以目前位置和 m_ProgressPosition 的水平差比較 ProgressDistance。達到門檻便更新基準並歸零卡住時間，否則累積 m_StuckSeconds；另外獨立累積繞障經過時間。

**設定與關聯**　StuckSeconds、ProgressDistance、DetourTimeoutSeconds 由 meleeAI 控制。後續是否等待重試由 F075 處理。

**界線與限制**　放電、受擊、死亡或沒有接地時會停止把靜止當成移動失敗。判斷只看位移幅度，並沒有計算是否真正更靠近玩家。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 157 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L157)。

### F075 繞障逾時後等待重試

**實作狀態**　遊戲已接入。

**用途與行為**　當敵人長時間沒有進展或繞障耗時過久，暫時停止追蹤並稍後重試，控制持續撞牆的行為。

**觸發與處理流程**　UpdateStuck 達門檻後設置 m_IsWaiting 和 RetrySeconds，並要求 Idle。UpdateWaiting 每幀倒數，結束時清除繞障、方向與進度記錄，使下一次追蹤重新評估當前地形。

**設定與關聯**　RetrySeconds 決定等待時間，StuckSeconds 與 DetourTimeoutSeconds 是進入等待的兩種來源，均位於 meleeAI。

**界線與限制**　等待期間仍可觸發放電威嚇；進入正常放電的距離與視線判斷在等待處理之前執行，因此近處玩家可能使敵人提早進入攻擊。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 109 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L109)。

### F076 等待期間的週期性放電

**實作狀態**　遊戲已接入。

**用途與行為**　讓因追蹤失敗而等待的近戰敵人仍能週期性放電，提供一種持續威脅及視覺反應。

**觸發與處理流程**　Update 每幀減少 m_ThreatRemaining；UpdateWaiting 中，只要等待尚未結束、威嚇倒數歸零且動作控制器接受 ElectricAttack，就重設 ThreatIntervalSeconds。實際蓄力與放電沿用一般攻擊流程。

**設定與關聯**　間隔由 meleeAI.threatIntervalSeconds 控制，動作仍受接地、放電恢復時間及 TriggerRange 開關限制。

**界線與限制**　這個分支沒有再次驗證玩家是否在放電半徑內或牆壁是否阻擋，因而可在追不上玩家時原地空放；它不是額外的遠距離攻擊。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 109 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L109)。

### F077 落腳處與允許落差檢查

**實作狀態**　遊戲已接入。

**用途與行為**　避免近戰敵人為了直接追蹤玩家，無條件走入沒有可落腳表面的深處。

**觸發與處理流程**　CanMove 通過牆壁位移檢查後，在預測位置呼叫 EnvironmentSurfaceQuery::FindSurface，以目前高度減 MaxDropHeight 作下限，預測高度加 GroundProbeHeight 作上限，尋找有效上表面。

**設定與關聯**　MaxDropHeight 及 GroundProbeHeight 位於 meleeAI；支援的表面來自共用地形集合，和 Foot IK 查詢共用幾何能力。

**界線與限制**　只要預測點查到範圍內表面就可行，沒有完整落下軌跡或跳躍求解。遠距離 AI 沒有呼叫這組近戰專用的 CanMove。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 34 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L34)。

### F078 向下方玩家接近邊緣

**實作狀態**　遊戲已接入。

**用途與行為**　讓玩家位於較低的平台時，近戰敵人能繼續走到邊緣，避免被一般水平停止距離提早擋住。

**觸發與處理流程**　UpdateMovement 發現正向可行，且玩家高度低於目前位置減 GroundProbeHeight，就明確設定朝玩家的移動方向，接著要求 Walk 或目前保留的移動狀態。實際離邊、落下與落地仍由移動元件處理。

**設定與關聯**　高度門檻與允許下降深度分別由 GroundProbeHeight、MaxDropHeight 控制，兩者均在 meleeAI。

**界線與限制**　仍必須先通過 CanMove 的牆壁及下方表面檢查。這個分支不增加跨越深坑、跳向對岸或主動跳躍的行為。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L191)。

### F079 放電蓄力與地面預警

**實作狀態**　遊戲已接入。

**用途與行為**　在近戰範圍攻擊前提供準備時間，讓玩家能從地面圈與電極特效辨識即將發生的放電。

**觸發與處理流程**　EnterState(ElectricAttack) 停止水平移動、維持方向並開始 ChargeSeconds 倒數，同時開啟蓄電電弧與音效。Update 取得蓄力進度，交給 GroundAttackWarning，以固定半徑、逐漸變濃的圈表示。

**設定與關聯**　electricAttack 的 chargeSeconds、radius、warningColor 控制演出；電弧層資料在 particles.json。

**界線與限制**　蓄力中離地會取消，受擊等狀態切換也會清理預警與蓄力音。圈表示設定的攻擊半徑，實際傷害使用身體中心的球形判定。

**主要實作**　[EnemyRobotMeleeActionController.cpp 第 32 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.cpp#L32)；[EnemyRobotMelee.cpp 第 142 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L142)。

### F080 全周放電與有效時間

**實作狀態**　遊戲已接入。

**用途與行為**　以敵人身體中心周圍的球形範圍傷害玩家，同時控制攻擊留下多久及何時能再次攻擊。

**觸發與處理流程**　蓄力歸零後 OnElectricDischarge 寫入球的中心、Radius 及 Attack，啟用 Collider 並設定 ActiveSeconds。EnemyRobotMelee::Update 倒數後關閉判定，動作控制器另以 RecoverySeconds 管理收招。

**設定與關聯**　傷害、命中強度、半徑、有效時間及恢復時間位於 electricAttack，命中傷害經 CharacterBase::TakeHit。

**界線與限制**　攻擊發生時建立的球心沒有每幀跟隨敵人重算。開始攻擊前一般會查牆，放電命中本身沒有逐目標再做地形遮擋檢查。

**主要實作**　[EnemyRobotMelee.cpp 第 230 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L230)。

### F081 每輪放電的單次傷害命中

**實作狀態**　遊戲已接入。

**用途與行為**　避免同一輪有效時間內，玩家每幀或多個 Hurt Collider 反覆扣血。

**觸發與處理流程**　放電時把 m_HasElectricDischargeHit 設為 false。OnCollision 確認本體存活、判定為 Attack 對 Hurt、敵我與攻擊啟用狀態後，先設旗標再呼叫 TakeHit；之後的碰撞直接略過。

**設定與關聯**　這個布林值由 EnemyRobotMelee 持有，與 ActiveSeconds 搭配；精準迴避 Sensor 的採否會先經 ResolveCollisions 處理。

**界線與限制**　盤點修正。程式使用一個全域於該輪放電的旗標，表示該輪總共只接受一次傷害命中。它沒有依每位玩家或每個敵對目標保存個別命中表。

**主要實作**　[EnemyRobotMelee.cpp 第 287 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L287)。

### F082 射擊距離、後退與瞄準完成判斷

**實作狀態**　遊戲已接入。

**用途與行為**　讓遠距離敵人維持可射擊區間，太近時後退、太遠時靠近，方向及冷卻條件都成立才開火。

**觸發與處理流程**　SelectAction 依序比較 RetreatDistance、AttackRange，再檢查冷卻與 IsAimed。IsAimed 以目前 Yaw 和目標水平角差判斷 AimTolerance，未瞄準完成時先待機轉向。

**設定與關聯**　shooting 內的 attackRange、retreatDistance、cooldownSeconds、aimTolerance 與 actions 的移動速度共同決定行為。

**界線與限制**　這裡沒有射線視線判斷或近戰式局部繞障。它可能對著牆開始射擊，射出的子彈再由地形碰撞停止。

**主要實作**　[EnemyRobotRangedAIController.cpp 第 89 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.cpp#L89)。

### F083 單發、多發與水平扇形彈幕

**實作狀態**　遊戲已接入。

**用途與行為**　透過同一套資料定義，產生正面單發或多顆等角度排列的扇形彈幕。

**觸發與處理流程**　動畫 Shoot 事件呼叫 OnShootEvent。它取得敵人世界朝向與 MuzzleOffset，Count 大於一時把 SpreadDegrees 平分為 count−1 個間距，再旋轉每顆速度並交給 BulletManager::Spawn。

**設定與關聯**　bullet_patterns.json 指定 count、spreadDegrees、projectileSpeed、存活時間、半徑及外觀；攻擊傷害來自敵人的 shooting.attack。

**界線與限制**　子彈以水平直線飛行，這個方法不處理垂直瞄準、追蹤彈、弧線或任意編排陣形。單發時忽略扇形角度。

**主要實作**　[EnemyRobotRanged.cpp 第 52 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotRanged.cpp#L52)。

### F084 多波射擊與方向保持

**實作狀態**　遊戲已接入。

**用途與行為**　讓一次攻擊包含數波射擊，並可選擇每波追蹤玩家或維持第一波方向，形成不同閃避節奏。

**觸發與處理流程**　AI 開始 Shoot 時記錄 Waves；每次實際發射後 OnWaveFired 減一。EachWave 保留目標位置，LockAtStart 在第一波發射後把方向鎖住，後續移除轉向目標。全部完成才開始整組冷卻。

**設定與關聯**　bullet_patterns.json 的 waves 及 aim 決定波數與模式；每波的時間由 Shoot 動畫及 ShootEnd 通知控制。

**界線與限制**　失去目標、被擊中或死亡會放棄剩餘波數並進冷卻。這裡沒有另外的每波秒數排程，也沒有每顆子彈重新追蹤玩家。

**主要實作**　[EnemyRobotRangedAIController.cpp 第 68 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.cpp#L68)。

### F085 敵人受擊動畫、硬直與閃色

**實作狀態**　遊戲已接入。

**用途與行為**　讓有效傷害有可見反應，並在受擊尚未結束時阻止 AI 接續一般行動。

**觸發與處理流程**　ApplyHitReaction 先套用共用晃動或擊退，再設定 Flash 顏色與剩餘時間。存活時轉入 Damaged，只有收到本次播放的 DamageEnd，且擊退結束並接地後，CanFinishDamage 才允許退出。

**設定與關聯**　body.hitFlashColor、hitFlashSeconds 控制閃色，enemy_robot_animations.json 控制受擊素材與 DamageEnd 時點。

**界線與限制**　敵人即使受到輕擊，也會進入自己的 Damaged 流程。致命傷略過受擊動作，直接死亡，但該次命中的閃色仍可先顯示。

**主要實作**　[EnemyRobotBase.cpp 第 237 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L237)；[EnemyRobotActionControllerBase.cpp 第 144 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.cpp#L144)。

### F086 敵人死亡、爆炸與移除

**實作狀態**　遊戲已接入。

**用途與行為**　死亡後先停用戰鬥與身體阻擋，播放死亡素材，最後產生爆炸粒子及音效再安全移除。

**觸發與處理流程**　OnDeath 停止移動聲、停用 Body/Hurt 並進 Dead。動作控制器只接受目前播放 ID 的 DeathRemove 事件，再呼叫 FinishDeath 生成 RobotExplosion 並向 ObjectManager 提出移除要求。

**設定與關聯**　死亡動畫與事件在 enemy_robot_animations.json，爆炸層在 particles.json，音效名稱在 sounds.json；具體效果更新由各管理器負責。

**界線與限制**　刪除點依賴素材事件，沒有額外倒數保底。爆炸粒子已交給 ParticleManager，因此本體移除後仍可存活到粒子壽命結束。

**主要實作**　[EnemyRobotBase.cpp 第 251 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L251)；[EnemyRobotBase.cpp 第 288 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L288)。

# 第 6 章　攝影機

本章對應 F087 至 F108，共 22 個原盤點索引。程式碼快照固定為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。以下是靜態實作核對，未啟動遊戲驗證畫面。

## 系統概觀

Game 在世界移動與碰撞完成後更新 CameraManager。一般遊戲由 GameplayCameraController 決定角度、注視點與構圖，再讓 CameraArm 處理支點跟隨、理想臂端、避障與恢復。鎖定資料來自玩家，Area 提供相機 Profile，玩家偏好提供操作倍率。

處理順序可讀成輸入與模式判定 → 角度及 Look Ahead → 鎖定構圖 → Arm 跟隨與避障 → 視線混合與 FOV → 遮擋物淡化。渲染時才套用命中震動。

**跨章關聯** 第 4 章決定鎖定ID與瞄準點，第 8 章消費 Alpha Dither 不透明度，第 10 章提供幾何查詢，第 11 章切換 Area 與勝利鏡頭，第 12、16 章提供偏好與編輯介面。

**盤點修正** F094 的背後復位須附上 FixedAngle 例外與角色先解鎖的流程。F097 與 F098 是同一 FocusRadius 系統的兩個子行為。F099 至 F102 屬縮臂避障，F103 則屬物件顯示淡化。Profile 的 FOV 平滑能力附於 F087，沿用原有索引，不另加功能編號。

## 功能說明

### F087 第三人稱攝影機

**實作狀態** 遊戲已接入。

**用途與觸發** GameScene 建立玩家後，CameraManager 的 ConfigureGameplay 保存世界與碰撞系統，並以 weak_ptr 觀察玩家；SelectCameraController 建立 GameplayCameraController。每幀在角色與碰撞更新後計算鏡頭，讓它追蹤本幀完成移動的角色。

**流程與設定** 控制器根據角色位置、Area 相機設定及 Camera Arm 產生位置與注視點，寫回 Camera。關卡 JSON 的 camera.profiles 決定 FOV、角度、Arm 與輸入方式，FOV 改變另以 FieldOfViewSmoothSpeed 平滑過渡。

**關聯與限制** 目標停用、失效或不在目前世界時停止追蹤。鏡頭採實時間更新，世界慢動作不會同比例拖慢操作。Photo Mode、編輯相機及勝利相機另有接管路徑。

**主要實作** [Source/Camera/CameraManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraManager.cpp#L90)。

### F088 Orbit 繞角色旋轉

**實作狀態** 遊戲已接入。

**用途與觸發** AreaCameraMode 為 Orbit 時，鏡頭位置以角色附近支點及 yaw、pitch 決定，玩家可從角色周圍查看環境。實際能否自由旋轉，另取決於 InputMode 是否為 Orbit 及當前是否進行 3D 鎖定。

**流程與設定** Update 讀取 CameraLook 與 MouseLookDelta，將輸入累加至水平、垂直角，再交給 CameraArm.Update 計算臂端。camera.profiles 保存模式、初始角度與控制器速度，個人偏好提供額外倍率。

**關聯與限制** 鎖定時改由目標構圖驅動角度；InputMode 為 None 時仍可追蹤，但手動輸入不旋轉。Orbit 描述鏡頭控制模式，無法直接代表角色一定採 Free3D 移動，可依區域分別配置。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L128)。

### F089 固定角度攝影機

**實作狀態** 遊戲已接入。

**用途與觸發** Area 將相機模式設為 FixedAngle 後，鏡頭維持設計者指定的水平與俯仰角，角色移動時仍由 Camera Arm 跟隨。適合側視或固定構圖區域。

**流程與設定** GameplayCameraController.Update 以 AngleSmoothSpeed 逐漸接近 YawDegrees、PitchDegrees；水平差使用角度餘數，避免跨越正負角度界線時繞遠路。數值位於關卡 camera.profiles，與 Area 的 cameraProfileId 連結。

**關聯與限制** 驗證器拒絕 FixedAngle 加 Orbit 輸入的組合；可以使用 LookAhead 或 None。這個模式固定的是視角，支點跟隨、避障及注視偏移仍會作用，因此畫面位置仍可能改變，玩家行走時攝影機也會跟著平移。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L175)。

### F090 滑鼠控制視角

**實作狀態** 遊戲已接入。

**用途與觸發** 遊戲相機允許 Orbit 輸入且沒有 3D 鎖定時，滑鼠移動可旋轉鏡頭。InputActions 提供單幀 MouseLookDelta，控制器直接把像素差換算為角度。

**流程與設定** 水平與垂直差乘上 MouseRadiansPerPixel，再套用玩家 MouseSensitivity 及各軸反轉。滑鼠差值本身已代表本幀距離，因此不再乘 deltaTime；接著合併鍵盤或手把角度變化，最後限制俯仰。

**關聯與限制** 基準換算率位於關卡相機 Profile，玩家倍率保存在本機偏好。輸入占用、暫停與游標限制由 Game／InputActions 安排；固定角度、None 輸入及鎖定構圖不走一般自由旋轉分支。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L182)。

### F091 鍵盤及手把視角控制

**實作狀態** 遊戲已接入。

**用途與觸發** IJKL 與手把右搖桿經 InputActions 形成 CameraLook。Orbit 輸入模式中，持續推住會持續旋轉；Photo Mode 與編輯相機也重用 CameraLook，但由自由相機控制器處理。

**流程與設定** 遊戲控制器將各軸乘上 YawSpeedDegrees 或 PitchSpeedDegrees、玩家 LookSensitivity 及 deltaTime，產生每幀旋轉量，再與滑鼠差合併。基準速度由 camera.profiles 的 controller 設定提供。

**關聯與限制** 這類輸入是持續方向量，與滑鼠差值採不同時間換算。3D 鎖定時右搖桿水平輸入可供目標切換，攝影機本身停止自由旋轉；實際搖桿死區由輸入層與鎖定切換設定共同處理。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L184)。

### F092 感度及各軸反轉

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家可分別調整滑鼠及 CameraLook 的操作感，並獨立反轉兩種來源的 X、Y 軸。Game 套用偏好後，CameraManager 將偏好傳入目前遊戲控制器；Debug 編輯相機接管時，保留中的遊戲控制器也同步更新。

**流程與設定** Update 先套用玩家來源別倍率，再套用 Profile 的 IsXInverted、IsYInverted 與旋轉速度。個人設定保存在 config/player_preferences.json，設計者基準值存於關卡 camera.profiles。

**關聯與限制** 兩層反轉會相乘，若同一軸兩層皆反轉便相互抵消。攝影機設定套用不會覆寫關卡作者的原始 Profile；選單與持久化流程見玩家設定章。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L186)。

### F093 俯仰角度限制

**實作狀態** 遊戲已接入。

**用途與觸發** 自由 Orbit 累加垂直輸入後，會把 pitch 夾在 MinPitchDegrees 與 MaxPitchDegrees 之間，避免鏡頭翻轉或形成與世界上方向平行的無效視線。

**流程與設定** SetSettings 先驗證有限數值與合法上下界，再立即限制當前 pitch；Update 每幀輸入後再次 clamp。限制來自 camera.profiles.controller，固定角度 Profile 另驗證其指定俯角，鎖定視線也使用接近正負90度前的安全界線。

**關聯與限制** 這些限制分別保護一般操作、固定構圖與鎖定構圖，未提供越過頭頂後繼續翻轉的相機行為。調整界線影響觀察範圍，不改變角色或碰撞體朝向。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L96)。

### F094 復位至角色背後

**實作狀態** 遊戲已接入，需補正原盤點的模式條件。

**用途與觸發** 玩家按 CameraReset 時，LucianCharacter 先清除鎖定；稍後相機 Update 才能接受同一幀的復位輸入。初次接管遊戲相機也可由 ResetFromCamera 排入一次背後復位。

**流程與設定** 控制器把 yaw 設成角色 yaw 加180度，pitch 使用 InitialPitchDegrees 並遵守上下限，同時清除鎖定視線偏移並重置 Arm 的平滑狀態。若 Area 是 FixedAngle，最終採該 Profile 的固定角度。

**關聯與限制** 原盤點所稱背後復位須附上模式條件。控制器在仍有鎖定目標時不直接執行復位，解鎖來自角色輸入流程；離開 Photo Mode 則還原保存的 Camera，與這個快捷復位不同。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L153)。

### F095 Camera Arm 長度與座標偏移

**實作狀態** 遊戲已接入。

**用途與觸發** CameraArm 將角色追蹤位置、TargetOffset、SocketOffset、yaw、pitch 與臂長合成鏡頭理想位置。這讓角色注視位置與實際鏡頭位置能分別調整，例如側移構圖或提高支點。

**流程與設定** TargetOffset 是世界座標偏移；SocketOffset 依 yaw 旋轉，垂直方向維持世界 Y。Update 由支點加鏡頭端偏移，再減去前向乘臂長，形成 DesiredPosition。關卡 camera.profiles.arm 保存這些參數。

**關聯與限制** SetSettings 驗證臂長必須為正且各值有限。鎖定構圖可提供執行時臂長覆蓋，不改寫作者的 ArmLength；接著仍須經跟隨與碰撞解算才得到有效的最終 EndPosition。

**主要實作** [Source/Camera/CameraArm.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraArm.cpp#L70)。

### F096 鏡頭位置平滑跟隨

**實作狀態** 遊戲已接入。

**用途與觸發** 角色移動或玩家旋轉鏡頭時，CameraArm 以指數補間追近目標位置，降低理想位置突然變化造成的畫面跳動。首次建立及顯式復位會直接就位。

**流程與設定** GetBlend 使用 1-exp(-speed*deltaTime)，PositionLagSpeed 控制追近程度；零速在此被定義成停用延遲並直接到位。未採 FocusRadius 時支點也依同一速率跟隨，鏡頭另保存未經碰撞修正的 LaggedPosition。

**關聯與限制** 參數位於關卡 camera.profiles.arm。碰撞後的位置不回灌成平滑目標，避免縮臂與追蹤互相拖慢；避障縮短及離障恢復仍有各自規則，不能只用跟隨速率解釋。

**主要實作** [Source/Camera/CameraArm.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraArm.cpp#L90)。

### F097 Focus Radius 追蹤緩衝

**實作狀態** 遊戲已接入。

**用途與觸發** FocusRadius 大於零時，支點可在角色目標附近保留一定距離，角色在小範圍活動時不必讓攝影機完全等量跟隨。此能力由現有 CameraArm 分支實作，可透過 Profile 啟用。

**流程與設定** CalculatePivotPosition 計算目標與舊支點距離，以半徑限制保留比例，再與 FocusCentering 的時間衰減取較小值。Update 把支點位移直接加到 LaggedPosition，避免同一段支點追蹤重複施加延遲。

**關聯與限制** 兩個參數位於 camera.profiles.arm，半徑為零時回到一般跟隨分支。這是追蹤支點的空間緩衝，鏡頭仍會因手動旋轉、避障或鎖定改變；不能直接視為畫面空間固定矩形死區。

**主要實作** [Source/Camera/CameraArm.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraArm.cpp#L45)。

### F098 緩衝支點回中心

**實作狀態** 遊戲已接入。

**用途與觸發** FocusRadius 已啟用時，FocusCentering 讓留在半徑內的支點逐漸靠回角色，避免角色停下後長期偏在構圖一側。它是 F097 緩衝區的回中行為，兩項共用同一份支點狀態。

**流程與設定** CalculatePivotPosition 以 pow(1-FocusCentering,deltaTime) 計算剩餘偏差比例，並同時遵守半徑上限。零表示在範圍內保持，1在正時間步直接回中；設定驗證只接受0至1。

**關聯與限制** 數值位於關卡 camera.profiles.arm，與 PositionLagSpeed 的追蹤延遲有不同計算。發生避障時程式可把支點直接拉回實際角色目標並重新探測，安全構圖會優先於原本回中過程。

**主要實作** [Source/Camera/CameraArm.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraArm.cpp#L60)。

### F099 攝影機障礙線段偵測

**實作狀態** 遊戲已接入。

**用途與觸發** CameraArm 開啟碰撞後，以追蹤支點到未修正臂端的線段查詢阻擋物，尋找最先接觸的位置。FocusRadius 啟用時改從實際角色支點探測，避免延遲支點落入牆內。

**流程與設定** RaycastCameraBlock 走訪世界中啟用且提供 CameraInteractionState 的物件，只使用適合相機的有效碰撞體，忽略玩家自身，再比較最小 hitT。Arm 的 collisionEnabled 與各物件 cameraInteraction 控制參與。

**關聯與限制** 這是線段查詢，未看到鏡頭體積的完整球掃掠。非 Stage 物件若包住射線起點且 hitT不大於零會略過，避免動態敵人或子彈使鏡頭縮至支點；實際畫面仍需遊玩驗證。

**主要實作** [Source/Collision/CollisionSystem.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L758)。

### F100 遇障立即縮臂

**實作狀態** 遊戲已接入。

**用途與觸發** F099 找到阻擋時，CameraArm 立即把相機限制在障礙前，降低鏡頭穿牆。safeLength 取原線段長乘 hitT，再扣 CollisionMargin，最小為零。

**流程與設定** 縮短方向沿支點到臂端的原線段，最後依 ActualLength 重建 EndPosition。遇到更近的障礙時不使用恢復補間，當幀直接採安全長度；FocusRadius 的支點若造成偏移，先回到實際追蹤支點並再查詢一次。

**關聯與限制** 留白距離位於關卡 camera.profiles.arm.collisionMargin。此流程會改變鏡頭位置，與 F103 的物件透明度變化分開；留白只是沿線距離，無法保證鏡頭近裁切面四角都不接觸環境。

**主要實作** [Source/Camera/CameraArm.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraArm.cpp#L117)。

### F101 離障平滑恢復鏡頭距離

**實作狀態** 遊戲已接入。

**用途與觸發** 鏡頭曾因阻擋縮短，之後可用安全長度增加時，CameraArm 不立即跳回完整臂長，而以 RecoverSpeed 逐漸拉遠。這也涵蓋障礙逐步遠離的情況。

**流程與設定** m_IsRecovering 保存需要恢復的狀態；每幀以指數補間增加 ActualLength，並夾在當前 safeLength 內。差距小於 epsilon 時直接到位，是否繼續保存恢復狀態取決於當下還有沒有障礙。

**關聯與限制** recoverSpeed 位於關卡相機 Arm 設定，零速代表此補間停用並直接到位。它只負責把已縮短的鏡頭拉回安全目標，普通跟隨、手動旋轉與鎖定臂長仍由各自設定決定；再次遇近障礙時立即縮短。

**主要實作** [Source/Camera/CameraArm.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraArm.cpp#L143)。

### F102 各物件的鏡頭阻擋開關

**實作狀態** 遊戲已接入。

**用途與觸發** 某物件提供 CameraInteractionState 且 IsCollisionEnabled 為 true，才會成為鏡頭避障候選。這能讓相同場景內的建築、地形、敵人或特定投射物有不同相機互動。

**流程與設定** RaycastCameraBlock 在幾何判斷前依物件啟用狀態、忽略對象、互動設定及 Collider 用途篩選。設定由關卡物件的 cameraInteraction 或該物件的專用資料讀入，Debug Inspector 可編輯。

**關聯與限制** CameraInteractionState 同時承載淡化設定，但阻擋開關與遮擋淡化開關互相獨立。沒有提供相機互動狀態的 UI、Sprite 或軌跡不會自動加入；單純新增 Body Collider 也不保證阻擋鏡頭。

**主要實作** [Source/Collision/CollisionSystem.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L758)。

### F103 遮住玩家的物件淡化

**實作狀態** 遊戲已接入。

**用途與觸發** Game 每幀呼叫 UpdateOcclusion。一般遊戲相機下，從鏡頭到玩家 Body 膠囊的兩端及中心建立三條視線；有交會的物件，若開啟遮擋淡化便降低不透明度。

**流程與設定** CameraInteractionState.UpdateFade 依遮擋與否，以不同每秒速率追近指定 opacity 或1。共用透明度與速率來自 assets/settings/gameplay_camera.json 的 occlusion，物件端 IsOcclusionFadeEnabled 決定參與，繪製時再交給 Alpha Dither。

**關聯與限制** 它改變物件顯示，不移動攝影機。Photo Mode、非遊戲鏡頭或玩家死亡時不建立遮擋射線，現有物件逐漸恢復；三條線只是可見性近似，無法涵蓋玩家整個輪廓。

**主要實作** [Source/Camera/CameraManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraManager.cpp#L250)。

### F104 Look Ahead 注視偏移

**實作狀態** 遊戲已接入。

**用途與觸發** Area 的 InputMode 設為 LookAhead 時，視角輸入轉成追蹤位置偏移，讓玩家查看角色周圍，同時保留設計者控制的主要角度。

**流程與設定** Update 合併 CameraLook 與滑鼠輔助量，限制各軸至正負1，依 LookAheadMaxOffset 換成最大偏移。WorldXZ 在世界水平面偏移；CameraLocal 依鏡頭水平右方向與垂直平面方向計算，再用 LookAheadSmoothSpeed 平滑。

**關聯與限制** 設定保存在關卡 camera.profiles。偏移最後加入玩家目標位置，所以 Arm 追蹤與避障也會受到影響。輸入在此代表絕對偏移程度，鬆開後回中，沒有累積成可無限拖動的相機位置。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L223)。

### F105 移動時的自動攝影機轉向

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家偏好啟用視線移動基準，且 Free3D、Orbit 模式允許鎖定構圖、玩家存活可操作，當幀有移動輸入與水平速度、又沒有手動視角輸入時，控制器自動調整 Arm 水平角。

**流程與設定** 它從未經避障縮短的 DesiredPosition 朝角色目標計算 desiredYaw，依 Profile 的 AngleSmoothSpeed 追近；FocusRadius 生效時先估算下一支點。IsCameraViewMovementEnabled 保存於本機偏好。

**關聯與限制** 手動滑鼠或 CameraLook 優先，一有輸入便跳過自動轉向。這個計算是在維持視線基準的移動感，並非所有模式都自動把相機對準角色朝向；固定角度及鎖定另走自己的流程。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L191)。

### F106 鎖定目標的距離構圖

**實作狀態** 遊戲已接入。

**用途與觸發** 角色位於 Free3D，且相機為 Orbit 加 Orbit 輸入時，有效鎖定目標會接管相機構圖。近距離注視點偏向玩家與敵人中間，距離增加後更偏向敵人。

**流程與設定** NearLookDistance 至 FarLookDistance 以 SmoothStep 插值，Arm yaw 平滑轉向玩家至敵人的方向。臂長依 MinArmLength、MaxArmLength、ArmDistanceScale 計算，再以 ArmLengthSpeed 追近，仍交給一般避障修正。設定位於 lucian.json 的 lockOn.framing。

**關聯與限制** 尺度使用玩家注視點至目標的空間距離。2D 模式可以保留目標與子機瞄準，但此分支不轉動鏡頭；沒有看到為敵我雙方完整包圍盒保證入鏡的求解。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L255)。

### F107 鎖定與解鎖的視線混合

**實作狀態** 遊戲已接入。

**用途與觸發** 進入 F106 鎖定構圖後，相機注視方向依 LockLookSpeed 平滑靠向目標；解除鎖定後，使用 UnlockLookSpeed 衰減先前保存的水平與垂直視線偏移，逐漸回到玩家追蹤。

**流程與設定** 控制器把目前與目標方向轉成 yaw、pitch，水平採最短角差，垂直加安全限制。解鎖時只衰減鎖定留下的偏移，玩家仍可移動滑鼠，避免手動輸入使返回流程永遠追不到終點。兩個速率位於 lucian.json 的 lockOn.framing。

**關聯與限制** Arm 本身的旋轉與臂長平滑分開計算，因此視線與相機位置可各自追近。切換至不允許3D鎖定構圖的模式時會清理偏移，這不會自行刪除角色所保存的鎖定ID。

**主要實作** [Source/Camera/GameplayCameraController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/GameplayCameraController.cpp#L306)。

### F108 命中攝影機震動

**實作狀態** 遊戲已接入。

**用途與觸發** SceneDefinitionApplier 把角色命中通知接到 CameraManager.RequestShake，只有 Medium、Heavy 強度且振幅與時間有效時才受理。一般遊戲鏡頭可震動，Photo Mode、編輯或勝利接管時會清除。

**流程與設定** 當幀要求先取最強者，再與執行中的強度比較。GetRenderCamera 複製基礎 Camera，只把描畫用注視點沿右、上方向做衰減圓周偏移；振幅、持續秒數及圈數來自 gameplay_camera.json 的 hitShake。

**關聯與限制** 原始 Camera 不被震動改寫，移動基準、跟隨及子機照準使用穩定視線。Light 不觸發鏡頭震動；視線長度退化或接近垂直時略過，避免無效方向。

**主要實作** [Source/Camera/CameraManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraManager.cpp#L221)。

# 第七章 動畫、IK 與角色晃動

本章涵蓋 F109 至 F130，以固定版本的實際程式與角色呼叫端為依據。骨骼動畫與二次運動共用最終姿勢，但各自有不同責任。

主要順序是動作控制器決定播放與時間，Animator 取樣及混合，角色移動完成後套用 Foot IK，再更新耳朵與裙子，最後同步裝備與繪製。RunTurn180 的素材位移需要在移動前取得，細節見 F120。判定與接續規則見第二章，工具操作見第十六章。

本章有三項歷史差異需保留。現有轉場模式為 Immediate 與 Early Exit；Foot IK 已有骨盆下降；接地取樣點目前採 Foot 下方。README 中較早的說法不作現況依據。所有項目僅完成靜態核對，未聲稱遊戲內效果已驗證。

### F109 骨骼動畫的位置、旋轉及縮放取樣

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　動畫播放到指定時間時，AnimationClip 依節點尋找動畫通道。位置與縮放在相鄰 key 間線性插值，旋轉使用四元數 Slerp 並正規化，最後重組局部行列。缺少整條通道或個別種類的 key 時，保留骨架原始局部姿勢，避免沒有旋轉資料的骨骼被轉回單位姿勢。

**設定、關聯與限制**　輸入資料來自匯入的動畫 clip；時間使用素材 ticks，再由 Animator 換算。這是 Lucian 與敵人動畫的共用取樣層，沒有自動重定向不同骨架，也不會自行判斷應播放哪個動作。

[主要實作 AnimationClip.cpp 第 7 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/AnimationClip.cpp#L7)

### F110 骨架階層行列與蒙皮行列重建

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 每次完成取樣、混合或姿勢修改後，依父節點順序把局部行列乘到父節點全域行列，再組合骨骼 Offset、節點姿勢與 RootInverse，產生供繪製使用的蒙皮行列。同一份最終姿勢也提供裝備掛接與 IK 後續查詢，讓各系統使用一致的骨架結果。

**設定、關聯與限制**　初始化要求父節點排在子節點之前，骨骼節點索引必須有效。設定依匯入 Skeleton 與固定骨骼容量；修改姿勢應走 ModifyLocalPose，讓重建一併執行。這裡處理骨架計算，角色世界位移仍交給角色與移動元件。

[主要實作 Animator.cpp 第 364 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L364)

### F111 GPU 骨骼蒙皮

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　角色繪製前由 SkinningPalette 將 Animator 的最終骨骼行列上傳 DX11 常數緩衝，骨骼頂點 Shader 再依頂點的骨骼索引與權重變形位置和方向。一般繪製、投影與法線偵錯都重用已計算姿勢，不在每個描畫 pass 再推進動畫時間。

**設定、關聯與限制**　骨骼上限由 SkinningConstants 共用定義，快照值為 128；傳入矩陣數量須符合容量。CPU 與 HLSL 採 row_major 佈局。這套能力已接入 Lucian 與敵人，並非 GPU 上模擬動畫，動畫取樣與混合目前仍在 CPU 執行。

[主要實作 SkinningPalette.cpp 第 35 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/SkinningPalette.cpp#L35)
[蒙皮頂點 Shader](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_SkinningVS.hlsl#L4)


### F112 動畫循環播放

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 以 deltaTime、TicksPerSecond 與播放速度累加時間。循環動畫用素材長度取餘數，因此待機、移動或其他指定循環的素材會從結尾接回開頭。事件收集另處理跨週期情況，單幀跨過多輪時仍能走訪相應標記。

**設定、關聯與限制**　是否循環由角色動畫定義決定，Lucian 使用 lucian_animations.json，敵人使用 enemy_robot_animations.json。循環只決定素材時間，不會自動重複觸發攻擊動作；動作接續仍由各角色的控制器管理。零長 clip 與速度零的行為受時間檢查限制。

[主要實作 Animator.cpp 第 12 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L12)

### F113 非循環動畫結束後保持最後姿勢

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　非循環動畫推進到素材結尾時，把時間限制在末尾，之後繼續取樣最後一幀。若動作另外指定 StopClipRatio，則在該比例保持，而混合進度仍可繼續完成。自然播放完成通知只發一次，供敵人死亡或其他行動結束處理使用。

**設定、關聯與限制**　Lucian 的動作控制器決定何時切回待機或下一個階段，所以畫面可能在保持姿勢後很快轉場。設定位於動作 playback 與動畫循環資料。IsPlaybackFinished 另要求非循環、沒有正在混合且到達完整 clip 結尾，與任意停止位置的判定分開。

[主要實作 Animator.cpp 第 266 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L266)

### F114 動畫播放速度及播放範圍控制

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　LucianAnimationController 從目前動作對應的播放表取得 Speed、StartClipRatio 與 StopClipRatio，開始時進入指定位置，更新時將速度和停止位置交給 Animator。不同動作可重用同一素材，卻以不同速率或片段播放，並支援階段切換時延續同一段素材。

**設定、關聯與限制**　調整位置主要是 lucian.json 各動作 phases 的 playback，素材循環性另在 lucian_animations.json。循環動畫與提前停止的組合受載入驗證限制。改變素材播放速度會影響以動畫時間決定的階段長度，但不會替任意動作自動產生 Root Motion。

[主要實作 LucianAnimationController.cpp 第 307 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L307)

### F115 動畫之間的姿勢混合

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　要求新動畫且混合時間大於零時，Animator 保存來源播放資料，讓來源與目標各自取樣，再按混合權重對每個骨骼的位置、縮放與四元數旋轉插值。來源可繼續播放，也可按轉場設定凍結目前姿勢，讓不同動作接續時減少姿勢突變。

**設定、關聯與限制**　角色控制器指定目標素材、開始位置、時間與曲線，Lucian 的配對資料位於 lucian_animation_transitions.json。缺少可混合素材或混合秒數無效時走立即播放。此層處理視覺姿勢，動作可否開始、判定窗及位移仍由 ActionController 決定。

[主要實作 Animator.cpp 第 90 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L90)

### F116 混合被打斷時從目前姿勢重新混合

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　在上一段混合尚未完成時再次 BlendTo，Animator 不回頭使用舊來源 clip，而是保存當下顯示的模型空間姿勢，作為新混合的起點。之後把來源姿勢與新目標的模型空間姿勢混合，再換回局部行列，降低接連取消或受擊轉場時的跳動。

**設定、關聯與限制**　同一機制也供 Preserve Current Pose、已保持的來源及轉身補正後姿勢使用。設定由轉場的 preserveCurrentPose 控制部分情況，正在混合的打斷則自動使用目前姿勢。它不會保留舊動作的攻擊事件，也不替來源動作延長有效判定。

[主要實作 Animator.cpp 第 109 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L109)

### F117 各動畫組合獨立設定轉場

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　LucianAnimationTransitions 以來源狀態與目標狀態的配對查找轉場資料，未登記的組合使用共通設定。角色在動作正式開始或預先顯示下一動畫時查詢相同資料，因此可單獨調整某一組銜接，同時保留其他組合的原有手感。

**設定、關聯與限制**　資料位於 assets/animation_settings/lucian_animation_transitions.json，包含混合時間、起始模式、退出比例、曲線與姿勢保留。每名角色持有執行設定，編輯器儲存不會自動改寫其他已存在角色的副本。這些配對不會新增未實作動作，也不取代動作接續規則。

[主要實作 LucianAnimationTransitions.cpp 第 100 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationTransitions.cpp#L100)

### F118 立即轉場與 Early Exit 提前顯示

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Immediate 在動作層允許正式接手時開始混合。Early Exit 由 ActionController 先提供下一動畫候選，來源播放跨過 ExitClipRatio 後，額外的顯示 Animator 提前混合到候選，而正式動作時計及事件繼續沿用原動作。候選改變時會從目前顯示姿勢混回。

**設定、關聯與限制**　設定在轉場配對的 startMode、exitClipRatio 與 blendSeconds。提前顯示同一目標正式接手時不重播顯示動畫。盤點修正，這份快照只接受 Immediate 與 EarlyExitTime，README 的 After Exit Time 歷史敘述不可當成現有第三模式；提前顯示也不會提前放行操作。

[主要實作 LucianAnimationController.cpp 第 327 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L327)

### F119 Linear 與 SmoothStep 混合曲線

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 先將經過混合秒數除以總秒數，得到零到一的進度。Linear 直接使用該值，SmoothStep 使用 p²乘以三減二p，讓混合開頭與結尾變化較緩，再把結果交給各骨骼插值。這會改變兩個姿勢的權重分配，來源與目標本身的播放速度仍各自前進。

**設定、關聯與限制**　曲線由 lucian_animation_transitions.json 的 curve 指定，F3 轉場編輯器可調整。此處只有兩種已實作曲線，沒有任意曲線編輯器或逐骨骼權重遮罩。混合完成後來源資料會清除，避免已結束的來源繼續影響姿勢。

[主要實作 Animator.cpp 第 255 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L255)

### F120 Root Motion 提取與姿勢補正

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　RunTurn180 播放時，控制器讀取 Hips 的前後位置與 Yaw，計算水平位移及角度差，再由 ConsumeRootMotionDelta 交給角色動作層。模型姿勢同步扣回已被角色採用的位移與旋轉，避免視覺與 Transform 同時移動造成雙倍效果，轉場來源也會做座標補正。

**設定、關聯與限制**　盤點修正，此快照的素材 Root Motion 提取主要接在 RunTurn180；一般攻擊前進採動作資料設定距離與播放區間。Hips 節點是此模型的必要條件。移動仍經地形解算，沒有把所有 FBX 的根節點自動套用為世界移動。

[主要實作 LucianAnimationController.cpp 第 169 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L169)

### F121 動畫事件排序、循環通知與播放識別

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 開始播放時建立新的 PlaybackId，複製並排序事件標記。更新時走訪本幀通過的區間，支援只發一次及每輪發送，並處理跨循環邊界的零點事件。非循環素材自然完成後另外發 Finished，接收端可依播放識別拒絕舊動畫遺留的通知。

**設定、關聯與限制**　敵人行動層已使用這些通知處理 Shoot、ShootEnd 與 DeathRemove。Lucian 的正式戰鬥事件另走 F122 的動作時計，以免先行顯示產生戰鬥效果。動畫來源與開始位置決定走訪範圍，從中間開始不會無條件補發所有早先事件。

[主要實作 Animator.cpp 第 142 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L142)

### F122 動作事件的四種時間基準

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Lucian 動作事件支援整招比例、階段比例、階段秒數與完整素材比例。DispatchActionEvents 把不同基準換算成本幀通過順序，再執行判定開關、命名粒子、音效或精準迴避範圍命中。事件可指定所屬階段，循環素材事件可設定只發一次或逐輪重複。

**設定、關聯與限制**　資料位於 lucian.json 各動作 events，名稱契約包含 HitboxOn、HitboxOff、Sound 與 Effect。事件隸屬正式動作，不由提前顯示或編輯預覽發出遊戲效果。動作及階段序號也用來停止循環效果，取消時會立即關閉攻擊判定。

[主要實作 LucianAction_AnimationEvents.cpp 第 18 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp#L18)

### F123 兩節腿部 Foot IK

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　角色接地且目前顯示動畫允許 IK 時，FootIK 先在腳部下方查詢可用表面，再用大腿與小腿長度求出膝蓋及腳踝目標，旋轉對應子樹，讓腳接近地面。目標距離限制在腿長可達範圍，膝蓋彎曲方向依綁定姿勢基準限制，以降低左右扭轉。

**設定、關聯與限制**　共通設定位於 lucian.json 的 footIK，骨架需要 UpperLeg、LowerLeg、Foot、Toes 的正確親子鏈。只修改局部骨架姿勢，不改角色 Transform 與 Body Collider。環境高度查詢與角色實際接地共用地形資料，但 IK 不負責阻擋角色穿牆。

[主要實作 FootIK.cpp 第 318 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L318)

### F124 足底依地面法線調整角度

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　完成腳踝位置解算後，AlignFootToSurface 用 Toes 的足底上方向與命中的地面法線建立旋轉，再校正足部前方，使鞋底朝向斜坡而盡量維持原有朝向。旋轉只作用在 Foot 子樹，腿部位置解算與足底方向處理依序執行。

**設定、關聯與限制**　旋轉比例由 footIK.rotationWeight 控制，零表示保留動畫角度；足底方向與前向基準由初始化骨架校正。此功能依單一腳部下方表面判定，沒有多點腳掌接觸模型或對鞋子每個頂點進行碰撞。過陡表面與可達距離仍受 IK 條件限制。

[主要實作 FootIK.cpp 第 415 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L415)

### F125 足部旋轉後的接觸位置再補正

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　姿勢求解後，CorrectFootContactAfterRotation 再取得目前的接地判定點，檢查它相對表面的帶符號距離。若有足夠誤差，就換算垂直位移、重新解一次腿部位置並對齊方向；誤差很小或表面接近垂直則略過。此路徑已接入 ApplyLeg，實際修正量受當前姿勢影響。

**設定、關聯與限制**　使用同次查詢得到的表面，不在此重新搜尋其他平台。補正沿世界垂直方向，並受到 positionWeight、腿長及法線垂直分量檢查限制。現有 Foot 下方判定點不直接隨足部旋轉偏移，不能據此宣稱已精確模擬整片鞋底。盤點修正，目前 GetSamplePosition 採 Foot 下方與 FootToSoleHeight，舊文件稱 Toes 單點的描述已與實作不一致。

[主要實作 FootIK.cpp 第 469 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L469)

### F126 腳部伸展不足時降低骨盆

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　FootIK 在處理雙腿之前，檢查各腳目標是否超出保留少量彎曲的腿部可達範圍，算出必要的下降量，選較大的需求並限制到 MaxPelvisDrop。骨盆及其子樹一起向下，之後雙腿再各自解算；下降量以指數補間跟隨目標，減少地面突然變化時跳動。

**設定、關聯與限制**　設定為 footIK.maxPelvisDrop 與 pelvisDropRatePerSecond，設為零可停用下降或改為立即跟隨。空中或動畫停用 IK 時清除下降狀態。只修正骨架外觀，沒有移動角色碰撞體。盤點修正，README 歷史段落的未加入骨盆修正已不適用。

[主要實作 FootIK.cpp 第 225 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L225)

### F127 各動畫獨立設定 Foot IK

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ApplyFootIK 每次依目前實際顯示的動畫定義，確認角色接地、IK 初始化完成及 IsFootIKEnabled。允許時才修改姿勢，並把該動畫的搜尋下界及接觸容許量交給 FootIK，使待機、走跑或攻擊可以有不同腳部貼地範圍。停用時也清除前次偵錯資訊與骨盆下降。

**設定、關聯與限制**　資料位於 lucian_animations.json 的 footIKEnabled、footIKSearchDown、footIKContactRange，共通範圍位於 lucian.json。動畫值用來擴大共通搜尋及接觸範圍，不能靠較小值縮窄共通下限。這不等同 IK 權重淡入淡出，各動畫開關本身採條件判定。

[主要實作 LucianAnimationController.cpp 第 272 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L272)

### F128 耳朵骨骼彈簧晃動

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Lucian 在動畫、Foot IK 與抓無人機身體傾斜確定後，對左右 Ear1 到 Ear2 骨鏈套用 BoneSpringChain。彈簧以動畫的預期末端為目標，根據目標速度變化產生慣性，再施加恢復力與指數阻尼，把末端偏移換回局部旋轉，因此頭部動作會帶動耳朵延遲擺動。

**設定、關聯與限制**　參數位於 lucian.json 的 earSpring，包含 stiffness、dampingRatePerSecond、inertia、maxDegrees。單次積分時間有上限，超過角度會回到限制位置。耳朵呼叫未傳碰撞膠囊，所以目前沒有耳朵與頭髮、頭部或場景的接觸解算。

[主要實作 LucianCharacter.cpp 第 521 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L521)
[骨鏈彈簧計算](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/BoneSpringChain.cpp#L68)


### F129 裙子骨骼彈簧晃動

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　玩家選擇骨骼彈簧方案時，UpdateSkirt 依最終腿部節點建立左右大腿與小腿四個膠囊，再對八組 Dress 骨鏈套用彈簧。末端偏移受慣性、阻尼與角度限制，進入腿部膠囊時向外推出，並去掉朝膠囊內的速度分量，讓裙骨保留沿腿滑動的擺動。

**設定、關聯與限制**　參數位於 lucian.json 的 skirt.spring 與骨彈簧專用腿半徑、留白，方案由玩家偏好 skirtMotion 選擇。切換方案會重設兩種模擬狀態，避免沿用不相容歷史。它修改骨骼姿勢，與 F130 的頂點布模擬擇一執行，沒有場景碰撞或裙片自碰撞。

[主要實作 LucianCharacter.cpp 第 467 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L467)
[骨鏈碰撞與擺動限制](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/BoneSpringChain.cpp#L90)


### F130 裙子頂點布料模擬

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　布料方案先依蒙皮姿勢得到動畫目標，將同位置且骨權重相同的 UV 接縫共用粒子，按 Dress 權重決定可動程度。固定小步長中積分恢復力、阻尼與重力，反覆修正三角形邊長及腿部膠囊碰撞，再把世界粒子換回模型位置，上傳動態網格並混合更新後面法線。

**設定、關聯與限制**　設定位於 lucian.json 的 skirt 內 followStrength、damping、gravity、edgeStiffness 等欄位，以及腿半徑及留白。位移、速度有上限，大幀延遲或瞬間移動會重設到動畫目標。與骨骼彈簧方案擇一使用；目前只處理腿部碰撞，沒有布料自碰撞、場景碰撞或風場，法線接縫也未另做跨頂點焊接。

[主要實作 SkirtCloth.cpp 第 236 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/SkirtCloth.cpp#L236)

[裙子資料設定](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/lucian.json#L108)

# 第 08 章　材質、光影與後處理

本章涵蓋 F131 至 F155。`Game::Draw()` 先建立 HDR 世界畫面及三層陰影，再繪製不透明物件、子彈、半透明物件與粒子。`PostProcessPipeline::Execute()` 依序安排 Bloom、Tone Mapping、Color Grading、Output Transform 及 FXAA，最後才疊加著地提示、HUD、文字及工具。未啟用的效果會被略過，輸出色彩轉換仍會執行。

盤點修正　README 保留了舊版「Tone Mapping 已合併 sRGB 輸出」及「粒子在後處理之後」的描述。本快照已將 Output Transform 拆成獨立 Pass，半透明世界與粒子也在 HDR 後處理之前。F155 是原清單的合併索引，內含調色與 FXAA 兩套能力，以下分別說明，維持既有編號。

本章的距離淡出與第 06 章攝影機遮擋淡化共用透明度入口。蒙皮姿勢由第 07 章提供；描邊及陰影只使用當幀結果，不再推進動畫。Debug 編輯入口見第 16 章。

### F131 Toon 卡通渲染

**實作狀態** 遊戲已接入。

**用途與流程** 把連續光照整理成明部與暗部，形成角色及地形的卡通外觀。模型 Pixel Shader 先取得基礎貼圖、材質色及表面法線，計算 Half Lambert，將它與外部陰影可視度相乘，再由 `ApplyToon()` 決定明暗混合，最後加入材質自發光及物件色彩覆寫。這條流程由一般靜態模型與骨骼模型共用。

**設定與界線** 光照及 Toon 值來自關卡的 Lighting Profile，可隨 Area 改變。實作使用單一方向光，沒有在此流程加入多點光源或完整 PBR 材質模型。Face SDF 材質會走 F135 的專用分支。

**主要實作** [ApplyToon 與 Shader 入口](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L92)

### F132 身體與臉部獨立 Toon 設定

**實作狀態** 遊戲已接入。

**用途與流程** 同一角色的臉與身體可以有不同陰影色、明暗門檻、柔和度及最低亮度。`ToonBuffer` 分別保存 `BodyToon` 與 `FaceToon`，Shader 以材質的 `FaceSDFEnable` 識別臉部，普通材質走身體分支；臉部停用 SDF 時，仍以臉部 Toon 值進行一般光照。

**設定與界線** 兩組值由場景 Lighting Profile 的 Toon 資料交給 `Renderer::SetToonParams()`。臉部識別依匯入材質資料，整個描畫批次使用相同判斷。開啟 Face SDF 時，部分一般 Toon 算法改由專用臉部算法接手，不能假設兩組參數的效果完全相同。

**主要實作** [BodyToon、FaceToon 與材質分支](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L50)

### F133 方向光、環境光與陰影色

**實作狀態** 遊戲已接入。

**用途與流程** 方向光提供世界中的主要入光方向與明部顏色，環境光給予整體底色，Toon 陰影色控制暗部的藝術表現。`Game::Draw()` 從目前場景取光源，再由 Renderer 寫入 GPU 常數；`ApplyToon()` 以基礎色乘上方向光或陰影色混合，最後另加基礎色乘環境光。

**設定與界線** 作者在關卡 Lighting Profile 設定，Area 可切換到另一組。環境光是常數色，不會自動分析天空或周圍反射；陰影色亦屬美術參數，沒有計算間接光反彈。這些色值在 Linear 空間使用，顯示轉換交給後處理末段。

**主要實作** [Renderer 光源與 Toon 常數更新](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Device/Renderer.cpp#L526)

### F134 Toon 明暗分界、柔和度與最低亮度

**實作狀態** 遊戲已接入。

**用途與流程** `ShadowThreshold` 決定落入明部或暗部的界線，`ShadowSmoothness` 控制界線寬度，`MinLight` 為一般 Toon 光照輸入設下限。`ApplyToon()` 先對 Half Lambert 與陰影乘積取最低亮度，再用 `smoothstep()` 形成明暗權重，因此同一張模型可以從硬邊切色調整到較柔和的明暗過渡。

**設定與界線** 數值來自身體及臉部的 Toon Profile。這些參數改變的是卡通分色規則，不會提高陰影貼圖解析度。Face SDF 分支還加入像素導數的抗鋸齒寬度，且沒有沿用一般 `MinLight` 計算，調整時要確認目前材質走哪一條分支。

**主要實作** [一般 Toon 的門檻計算](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L92)

### F135 Face SDF 臉部陰影

**實作狀態** 遊戲已接入。

**用途與流程** 用專用貼圖控制臉的明暗形狀，減少臉部幾何法線造成的碎裂陰影。`ComputeFaceSDFLighting()` 把光方向投影到頭部的水平面，依左右方向選 SDF 貼圖的 R 或 G 通道，再結合頭部前方與光線的關係。`ApplyFaceSDF()` 依臉部門檻產生分色，使用 `fwidth()` 為邊緣提供像素尺度的平滑。

**設定與界線** `rendering.json` 的 `lucian.faceSdfEnabled` 控制總開關，模型需要正確的臉部材質標記及 Face UV。這是依特定素材建立的風格化臉部光照；換模型時必須一起檢查貼圖、材質與 UV，僅開啟布林值無法自動適配任意角色。

**主要實作** [Face SDF 光照與分色](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L115)

### F136 依頭部骨骼姿勢更新 Face SDF 方向

**實作狀態** 遊戲已接入。

**用途與流程** 臉部陰影會跟著頭轉動，避免身體朝向與頭部朝向不一致時光照仍固定。`LucianCharacter::BindFaceSDF()` 取得當幀 Head 節點行列，組合角色模型的世界姿勢，再建立前、右、上三個方向與頭部位置，交給 `Renderer::SetFaceSDF()`。Shader 用這些方向判斷光從臉的哪一邊照入。

**設定與界線** Head 節點名稱與模型軸向是素材契約，初始化時缺少必要節點會失敗。它依賴動畫與程序姿勢已完成的當幀資料，和 F135 的貼圖算法配合。方向更新本身沒有新增頭部注視或看向目標的動畫功能。

**主要實作** [Head 骨骼與 SDF 方向更新](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L1164)

### F137 臉部外部投影獨立取樣

**實作狀態** 遊戲已接入。

**用途與流程** 保留 Face SDF 的臉部自體明暗，同時讓其他物件的投影可以影響臉。`ComputeFaceCastShadowVisibility()` 從頭部基準位置往光源方向偏移，再以 `ComputePointShadowVisibility()` 取一次世界陰影可視度，乘進臉部 SDF 光照輸入。取樣點沿光方向移動，用來減少自己的頭髮或頭部造成額外遮蔽。

**設定與界線** `lucian.faceCastShadowEnabled` 與 `faceShadowSampleOffset` 位於 `rendering.json`。這是一個頭部附近的代表點，整張臉共用該結果，沒有逐像素解析外部陰影。偏移過大也可能略過靠近頭部的遮擋，需依素材調整。

**主要實作** [臉部外部投影取樣](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L135)

### F138 Alpha Dither 透明度處理

**實作狀態** 遊戲已接入。

**用途與流程** 把連續透明度轉成螢幕上的保留與丟棄像素，讓一般模型使用裁切方式呈現淡化。`ApplyAlphaDither()` 合成材質 Alpha、近遠距離淡出及攝影機遮擋透明度，再取樣重複鋪排的 Dither 貼圖；透明度低於圖樣值時執行 `discard`。描邊分支也使用相同入口，讓本體與外框一起淡出。

**設定與界線** 圖樣大小、近遠距離位於 `rendering.json`，遮擋透明度來自 CameraInteractionState。此實作沒有時間抖動累積，低透明度會保留可見的點狀圖樣。它也不會因為改變 Alpha 自動把物件搬到另一個 RenderLayer。

**主要實作** [Alpha Dither 合成與像素裁切](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L62)

### F139 攝影機近距離淡出

**實作狀態** 遊戲已接入。

**用途與流程** 鏡頭太靠近模型時逐漸降低可見度，避免角色或牆面佔滿畫面。Shader 以每個像素的世界位置到攝影機的距離，將 `NearFadeEnd` 至 `NearFadeStart` 換成由零到一的權重，再送入 Dither 裁切。因此模型靠近鏡頭的一側可以比遠側更早淡出，無須修改幾何。

**設定與界線** 全域預設位於 `defaultAlphaDither`，Lucian 有獨立的 `lucian.alphaDither`，物件還能覆寫距離。它不會推開攝影機或改變碰撞，與第 06 章的避障是兩項配合的能力。停用近距離淡出時，解析器會提供不產生近淡出的參數。

**主要實作** [近距離權重與 Dither](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L62)

### F140 遠距離物件淡出

**實作狀態** 遊戲已接入。

**用途與流程** 物件超過指定距離後漸漸消失，降低遠處物件直接跳出的突兀感。`ApplyAlphaDither()` 把 `FarFadeStart` 至 `FarFadeEnd` 轉成由一到零的權重，與基礎透明度和近淡出結果相乘。本快照共用預設為 50 至 55 世界單位，但各物件可選擇停用或覆寫。

**設定與界線** 設定在 `rendering.json` 及物件攝影機互動資料。這是像素可見度處理，物件的更新、AI、碰撞與資源仍然存在；不能把它視為距離停用或 LOD 系統。部分特殊繪製路徑會主動停用遠淡出，查畫面時要確認使用哪個綁定入口。

**主要實作** [遠距離淡出權重](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L70)

### F141 每物件的距離淡出開關與覆寫

**實作狀態** 遊戲已接入。

**用途與流程** 讓不同物件使用共通距離或局部例外，例如角色、建築、子彈不必同時消失。`ResolveCameraDitherParams()` 先複製預設值，再檢查近淡出與遠淡出的開關；啟用時只以存在的 optional 距離覆寫，停用時則取消對應淡出。Renderer 在物件繪製前將解析結果與當前遮擋透明度一起綁定。

**設定與界線** 預設來自 `rendering.json`，物件資料來自關卡的 CameraInteraction 設定與個別發射物設定。覆寫只影響該物件，不修改共用材質。可見度仍由 Shader 決定，物件碰撞與生命週期不受這些開關控制。

**主要實作** [距離設定解析](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/AlphaDitherResolve.h#L9)

### F142 模型外擴描邊

**實作狀態** 遊戲已接入。

**用途與流程** 模型先正常繪製，再以正面剔除重畫向法線外擴的外殼，只露出背面形成輪廓線。`StaticModel::Draw()` 與 `SkinnedModel::Draw()` 的外觀版本負責額外提交，VS 使用完成蒙皮及縮放補正後的法線外推，PS 在描邊模式輸出設定顏色並保留材質 Alpha 與 Dither 規則。

**設定與界線** `Outline.IsEnabled` 決定是否提交第二次描畫，骨骼模型沿用本幀骨姿勢。這是幾何外殼輪廓，效果受網格拓撲、硬邊與深度遮擋影響，沒有額外的螢幕空間內部線條偵測。描邊也會增加模型提交成本。

**主要實作** [靜態模型的描邊提交](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Model/StaticModel.cpp#L104)

### F143 依距離調整描邊寬度

**實作狀態** 遊戲已接入。

**用途與流程** `ComputeOutlineExpansion()` 用物件原點到攝影機的距離，在近距離外推量與遠距離外推量之間插值，使同一物件隨距離改變輪廓厚度。範圍以外維持端點值，近遠距離相同時使用階段切換。計算結果供整個物件使用，避免同一模型不同頂點因距離略差而產生不一致厚度。

**設定與界線** `nearDistance`、`farDistance`、`nearExpansion`、`farExpansion` 在 `rendering.json` 的 Outline 分組。外推量使用世界單位，沒有直接保證固定像素寬度；畫面解析度、透視、縮放與網格法線仍會改變觀感。

**主要實作** [描邊距離與外推計算](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/Outline.hlsli#L16)

### F144 按物件類型管理描邊

**實作狀態** 遊戲已接入，Debug 可編輯。

**用途與流程** `DecodeOutline()` 先讀完整 defaults，再為地形、Lucian、兩類敵人、Goal、建築及玩家劍與無人機合成各自設定。`SceneDefinitionApplier` 建立世界物件時，把對應類型的值交給物件外觀；Debug 調整共用設定時，也會更新現有對象，因此同類型的全部物件能一致變更。

**設定與界線** 資料存於 `rendering.json.outline`，各類型只需寫與 defaults 不同的值。本快照 Lucian、本體劍及無人機都已開啟描邊。它是類型共用的作者設定，關卡中的每個物件仍有自己的 Tint，兩者的保存位置不同。

**主要實作** [描邊類型及 defaults 合成](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Settings/RenderingSettingsLoader.cpp#L156)

### F145 每物件 Tint 與 Flash 色彩覆寫

**實作狀態** 遊戲已接入。

**用途與流程** `ModelAppearance::Parameters` 保存單一物件的 Tint 與 Flash。Tint 乘上本來顏色及 Alpha，Flash 以強度混入指定色，受擊邏輯可藉此閃紅；模型每次繪製前由 `Renderer::SetInstanceOverride()` 更新共用 GPU 常數，Shader 最後套用，不必為每個角色複製模型材質。

**設定與界線** 關卡可保存物件 Tint，Flash 的持續與消退由角色受擊流程管理。共享模型與材質保持不變，故兩個共用模型的物件能各自著色。Flash 本身沒有時間控制，單純設定值後不會自動消失；Alpha 也不會自動改變繪製層。

**主要實作** [物件外觀資料](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/ModelAppearance.h#L13)

### F146 每物件覆寫基礎色貼圖

**實作狀態** 共用能力已實作，無人機等使用端已接入。

**用途與流程** `SetTextureOverride()` 依材質編號保留物件自己的貼圖參照。StaticModel 或 SkinnedModel 描畫各 Mesh 時，查該材質的覆寫槽，交給 `ModelMaterial::SetGpu()` 選擇覆寫貼圖或模型原貼圖，並同步 `TextureEnable`。空指標或未成功載入的覆寫會退回預設貼圖。

**設定與界線** 編號以模型材質清單為準，圖片須符合該材質的 UV。這個入口覆寫 Diffuse／基礎色，不包含任意 Normal、Roughness 或其他貼圖通道，也不建立材質副本。盤點修正　它是程式端能力，不能據此推定已有玩家換裝或完整貼圖資產編輯器。

**主要實作** [貼圖選擇及材質綁定](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/ModelMaterial.cpp#L19)

### F147 建築貼圖 Alpha Cutout

**實作狀態** 遊戲已接入。

**用途與流程** 建築使用專用 Shader 包裝，在一般 Toon Pixel Shader 編譯時開啟 `BUILDING_ALPHA_CUTOUT`。主程式取基礎貼圖之後，先以 Alpha 0.5 為門檻執行裁切，讓樹葉、欄杆等貼圖透明區域不畫成完整矩形。建築陰影也有專用 Alpha 裁切 Shader，讓投影保留同樣的鏤空形狀。

**設定與界線** 路徑由 StageBuilding 的 Shader 載入決定，素材 Alpha 控制形狀。門檻寫在 Shader 內，目前沒有每材質獨立門檻設定。它是二值裁切，若素材需要半透明玻璃等效果，還須使用適合的混合與渲染路徑。

**主要實作** [建築 Alpha Cutout 分支](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L166)

### F148 三層 Cascaded Shadow Maps

**實作狀態** 遊戲已接入。

**用途與流程** 將攝影機可見深度分成近、中、遠三段，各自建立方向光視圖及正交投影。`ShadowMapPass::Render()` 依序把投影物件畫入三層 R32_FLOAT 貼圖，正常場景 Shader 再依攝影機深度選擇對應層比較。近層用較小世界範圍覆蓋相同貼圖解析度，得到較細的近景陰影。

**設定與界線** `shadow` 分組提供距離、分層比例、投影餘量及品質；品質對應 1024、2048、4096。玩家可覆寫陰影品質。物件必須透過 ShadowCaster 路徑提交，超過最大距離的區域會淡回無遮蔽，沒有另外產生無限遠陰影。

**主要實作** [三層陰影建立與繪製](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/Shadow/ShadowMapPass.cpp#L192)

### F149 PCF 陰影濾波

**實作狀態** 遊戲已接入。

**用途與流程** 陰影比較不只取單一位置，`SampleShadowCascade()` 以設定半徑走訪鄰近 Texel，使用 Comparison Sampler 比較接收點深度，最後平均可見比例。它讓硬邊陰影的鋸齒較柔和，半徑為零時仍保留單點比較與取樣器本身的線性比較行為。

**設定與界線** `shadow.pcfRadius` 限於 0 至 3，最大為 7 乘 7 次比較，品質解析度也會影響世界中的濾波寬度。這個算法沒有依光源大小或遮擋物距離計算變化的半影，增加半徑主要是擴大固定範圍濾波，同時增加取樣成本。

**主要實作** [PCF 取樣迴圈](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/ShadowSampling.hlsli#L31)

### F150 陰影層間混合與穩定化

**實作狀態** 遊戲已接入。

**用途與流程** 接近分層邊界時，Shader 同時取當前與下一層並平滑混合；最後一層則混到無遮蔽，減少邊界突然跳變。CPU 建立各層時，用固定刻度半徑包住範圍，再把光空間中心對齊陰影 Texel，降低鏡頭移動及旋轉造成的陰影閃爍，並保留 PCF 邊界餘量。

**設定與界線** `cascadeBlendFraction` 控制混合比例，分層比例、最大距離及品質會一起影響穩定性。這些處理只減少離散採樣變化，不能保證任何鏡頭與場景都完全無閃爍；畫質資源建立失敗時程式保留舊資源。

**主要實作** [穩定包圍範圍與 Texel 對齊](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/Shadow/ShadowMapPass.cpp#L300)

### F151 陰影深度偏移、法線偏移與受光角度限制

**實作狀態** 遊戲已接入。

**用途與流程** 深度偏移在陰影比較前扣除數值，法線偏移則按世界 Texel 尺寸及表面背離光線的程度移動接收點，以減少自我陰影斑紋。`ComputeShadowVisibility()` 另外比較 NdotL 與門檻，背光面可直接判成陰影，再與設定的整體強度混合。

**設定與界線** `depthBias`、`normalOffsetScale`、`ndotlCutoff` 與 `strength` 位於 `rendering.json.shadow`。偏移過大可能讓投影與物體分離，過小則可能留下 Acne。F137 的臉部代表點取樣刻意略過一般法線偏移與受光角度強制陰影，不能用相同規則解釋臉部。

**主要實作** [接收點補正與陰影可視度](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/ShadowSampling.hlsli#L105)

### F152 HDR 浮點渲染

**實作狀態** 遊戲已接入。

**用途與流程** 世界畫面先畫入 `R16G16B16A16_FLOAT`，保留超過一的亮度，供 Bloom 與 Tone Mapping 使用。`PostProcessTarget::EnsureSize()` 建立可當描畫目標及 Shader 輸入的貼圖，只在尺寸改變時重建。`Game::Draw()` 把不透明、半透明、敵彈與粒子畫到這個流程內，後處理結束才畫 HUD 與文字。

**設定與界線** 此處的 HDR 指內部數值範圍，最終仍經 sRGB 輸出到一般 Back Buffer，沒有看到 HDR10 顯示器輸出流程。場景與工作目標共用視窗解析度，尚未提供獨立內部解析度比例。背景色也先轉 Linear 再清除。

**主要實作** [浮點描畫目標建立](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/PostProcess/PostProcessTarget.cpp#L5)

### F153 Exposure 與 PBR Neutral Tone Mapping

**實作狀態** 遊戲已接入。

**用途與流程** HDR 圖像在 Bloom 之後送入 Tone Mapping。Shader 先取非負 Linear 色，啟用時乘 Exposure，再用 `PbrNeutralToneMapping()` 壓縮高亮並適度降低高亮飽和度，輸出零至一的 Linear 色；停用時直接截限原始 HDR 色。之後還會經調色及獨立 Output Transform。

**設定與界線** `toneMapping.enabled` 與 `exposure` 位於 `rendering.json`，Exposure 驗證範圍為 0.01 至 16，沒有自動曝光量測。盤點修正　檔名與舊註解可能讓人以為此 Pass 直接輸出 sRGB，本快照的色彩轉換已移到後段獨立 Shader。

**主要實作** [PBR Neutral 與曝光入口](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/ToneMappingPS.hlsl#L12)

### F154 Bloom 高亮提取、模糊與合成

**實作狀態** 遊戲已接入。

**用途與流程** `BloomPass::Execute()` 以半解析度取出超過門檻的亮部，交替執行水平與垂直模糊，再乘強度加回原始 HDR。提取可依亮度或 RGB 最大通道判定，因此也能讓飽和紅、藍材質產生光暈。流程放在 Tone Mapping 之前，模型、敵彈與粒子都可參與發光。

**設定與界線** `bloom` 保存開關、門檻、強度、模糊迭代數及最大通道提取選項，強度為零時整段略過。這是螢幕圖像的光暈，沒有對附近場景施加真正動態光源。HUD 在後處理後繪製，通常不會受這段 Bloom 影響。

**主要實作** [Bloom 提取、雙向模糊及合成排程](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/PostProcess/BloomPass.cpp#L63)

### F155 Color Grading 與 FXAA

**實作狀態** 遊戲已接入，本索引合併兩組功能。

**用途與流程** 調色先在 Tone Mapping 後的 Linear SDR 調整對比、飽和度及簡化冷暖倍率，超界後截限。Output Transform 接著轉成 sRGB；FXAA 使用顯示空間的鄰近像素亮度差估計邊緣並沿方向混合，處理完成才疊加 HUD。兩者由 `PostProcessPipeline::Execute()` 各自判斷開關。

**設定與界線** `colorGrading` 的對比與飽和度為 0 至 2，色溫為負一至一，`fxaa.enabled` 控制抗鋸齒。調色沒有 LUT 或自訂曲線，FXAA 也沒有歷史畫面、運動向量或 TAA。若要按技術能力重新計數，調色與 FXAA 應分列，本文件保留 F155 方便追溯原清單。

**主要實作** [後處理順序與獨立開關](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/PostProcess/PostProcessPipeline.cpp#L62)

# 第九章 粒子、劍光與視覺演出

本章涵蓋 F156 至 F174。ParticleEffectPresets 讀取可重用的資料，ParticleEmitter 管理一組層，ParticleManager 持有粒子並更新和繪製。角色、敵人與子彈只決定何時、在哪裡要求效果；命中與傷害仍由戰鬥系統處理。

劍的 Ribbon 與反擊分身是另一條幾何表現流程，使用真實劍端點或分身姿勢產生帶面，沒有把整條軌跡直接當成攻擊體。粒子與劍光都參與 HDR 世界繪製，後處理與 Bloom 見第八章，事件時序見第七章。

實作狀態區分已使用的預設與僅具備的共用選項。半球發射、多張貼圖切換已有程式能力，現有資料未見完整使用例。所有敘述為固定版本靜態核對。

### F156 多層粒子組成命名特效

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleEffectPresets 讀取 particles.json 的 layerDefaults、layers 與 effects，先驗證所有粒子層，再依效果名稱收集各層。ParticleEmitter 為每層建立獨立發射元，讓一次命名效果可同時包含火焰、煙、火花或碎片；任何一層建立失敗時，整個替換不會半套用。

**設定、關聯與限制**　目前 RobotExplosion 組合五層，RobotElectricDischarge 組合三層，角色與子彈以效果名稱要求播放。素材路徑、atlas 與生成參數在粒子資料檔，開始和停止時機交給使用端。某個未使用層格式錯誤也會阻止該資料檔讀取，方便早期發現壞設定。

[主要實作 ParticleEffectPresets.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleEffectPresets.cpp#L191)

### F157 單次爆發與持續發射

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Emit 依每層 burstCount 一次生成，Play 先在指定位置爆發，效果標為 loop 時再啟用持續發射。ParticleManager 每幀累加各發射元時間，跨過 spawnInterval 就依 spawnCount 範圍生成粒子，適合電弧、蓄力火焰等持續效果，也可純手動發射。

**設定、關聯與限制**　設定在 particles.json 的 effects.loop、各層 burstCount、spawnInterval 與 spawnCount。循環效果至少需要一個能持續生成的層。單幀補發有 64 次上限，避免長時間停頓後一次補出過量粒子；實際上限另受各層 maxParticles 限制。

[主要實作 ParticleEmitter.cpp 第 50 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleEmitter.cpp#L50)

### F158 停止發射後保留既有粒子

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　停止或銷毀 ParticleEmitter 時只取消發射元的登錄與持續發射，ParticleManager 繼續持有已生成粒子所需的設定及貼圖。每幀照常更新粒子直到壽命結束，當該發射元已取消且存活數歸零才回收資料，使敵人本體移除後爆炸與煙霧仍能播完。

**設定、關聯與限制**　一般停止使用 SetEmissionEnabled 或 UnregisterEmitter，若要立刻清空才走 ClearParticles 或世界清理。這種生命週期與動作的循環效果中斷相連，但所有權分開。切換關卡時 Game 清除粒子世界，不能依賴它們跨場景自然播完。

[主要實作 ParticleManager.cpp 第 131 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L131)

### F159 Billboard 與 Cross 交叉平面粒子

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　一般粒子把位置與旋轉交給 SpriteBillboard，繪製時面向目前攝影機。Cross 模式改用給定座標框架，畫一片平面及繞 X 軸九十度的第二片，讓附在電極附近的電弧從不同方向都較容易看見，且可跟隨骨骼附件方向。

**設定、關聯與限制**　particles.json 的 facing 選 billboard 或 cross，近戰機器人的 RobotElectricArc 與 RobotElectricCharge 已使用 cross。兩個平面沒有立體體積與光照求解；深度採只讀、雙面繪製。Cross 的尺寸、角度和附件框架仍由粒子及發射元設定決定。

[主要實作 ParticleManager.cpp 第 339 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L339)

### F160 各軸、球形與半球形初速度

**實作狀態**　共用能力，AxisRange 與 Sphere 已由現有特效使用。

**用途、觸發與流程**　GenerateVelocity 在 AxisRange 模式分別取 XYZ 的最小與最大範圍。Sphere 在單位球內取隨機向量、正規化後乘隨機速度，Hemisphere 另外將 Y 變成正值，提供向上半球擴散。這些值在粒子出生時決定，之後交給重力更新。

**設定、關聯與限制**　設定為 velocityDistribution、velocityMin、velocityMax 及 speed。盤點修正，半球模式程式已具備，這份快照的現有粒子預設未見 Hemisphere 使用例；它屬可配置的共用能力。設定沒有任意錐形方向、風場或根據碰撞反射的發射模型。

[主要實作 ParticleManager.cpp 第 386 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L386)

### F161 粒子出生範圍與延遲

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　SpawnParticle 在發射元位置周圍隨機選水平角度、半徑與高度，再保存出生延遲。ParticleManager 更新時先消耗 delay，剩餘時間才加入粒子年齡與移動；尚未到時間的粒子不繪製，因此可用多層延遲形成爆炸後續火焰或殘留電弧。

**設定、關聯與限制**　設定在各粒子層 spawnRadius、spawnHeight 與 spawnDelay，支援固定值或範圍。半徑採直接均勻取值，沒有面積均勻分布保證。延遲粒子已占用該層存活容量；移動中的一般世界發射元更新位置只影響後續生成，已發射粒子不會全部被拉回新位置。

[主要實作 ParticleManager.cpp 第 413 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L413)

### F162 粒子的隨機生命與外觀參數

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每個粒子出生時，獨立抽取壽命、起始及結束大小、初始旋轉角與角速度，再把它們存在粒子本身。相同效果中的碎片和火花因此有不同節奏，後續更新不會每幀重抽，能保持一顆粒子的外觀連續性。超過壽命就回收並更新發射元存活數。

**設定、關聯與限制**　資料位於 particles.json 的 lifeTime、startScale、endScale、rotation、rotationSpeed 等欄位。顏色目前由各層固定起終值提供，沒有隨機色漸層。粒子數受 maxParticles 限制，隨機來源沒有對外提供本次效果種子，無法據此宣稱每次重播完全一致。

[主要實作 ParticleManager.cpp 第 413 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L413)

### F163 粒子重力與速度更新

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleManager 在消耗出生延遲後，以本次剩餘秒數增加年齡，將 gravity 乘時間自 Y 速度扣除，再以速度積分位置，並累加旋轉。正重力向下，負重力可讓煙往上飄，所有效果共用這條更新流程。慢動作或世界暫停時，使用 Game 傳入的遊戲時間。

**設定、關聯與限制**　重力在 particles.json 各層 gravity 調整，初速度見 F160。此處使用單步速度及位置積分，沒有粒子與地面、角色的碰撞，亦無固定物理細分。想改火花彈跳或煙受風影響，需要額外行為；單純增加設定欄位不會自動具備這些效果。

[主要實作 ParticleManager.cpp 第 222 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L222)

### F164 粒子顏色、尺寸與淡入淡出

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　繪製時用年齡除以壽命取得進度，線性插值大小與 RGB。Alpha 另外由 fadeOutStart 決定何時從起始值變到結束值，fadeInEnd 可在開頭再乘上漸入比例。RGB 轉為線性空間後交給粒子 Shader，讓煙霧逐漸出現、擴散並消失。

**設定、關聯與限制**　設定為 startColor、endColor、startScale、endScale、fadeInEnd 與 fadeOutStart，尺寸可保留 atlas 圖格長寬比。這是一段式起終插值，沒有任意曲線或多個顏色控制點。透明度與 RGB 的時間處理分開，調整淡出起點不會同步改變尺寸進度。

[主要實作 ParticleManager.cpp 第 312 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L312)

### F165 Sprite Atlas 動畫與隨機圖格

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleManager 依 atlasColumns、atlasRows 算圖格 UV，加入 atlasFrameStart 後選擇相對影格。動畫可按生命進度推進，或出生時隨機選一格並保持，用來共用爆炸圖集、電弧與碎片素材。繪製時還套用圖格 padding，減少取樣到相鄰圖片。

**設定、關聯與限制**　設定位於 particles.json 的 frameCount、randomAtlasFrame、frameOffset 等欄位。多張圖片順序能力另見 F166。圖集只是規則列欄切割，沒有任意矩形打包資料，也沒有骨骼動畫。frameCount 與起點會受圖集總格數限制，錯誤素材格式由讀取器驗證。

[主要實作 ParticleManager.cpp 第 290 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L290)

### F166 貼圖序列與循環影格播放

**實作狀態**　共用能力，多圖格及循環影格已接入。

**用途、觸發與流程**　當 textureSequence 開啟時，Draw 可按壽命進度從 textures 清單選擇圖片，並以相同序列模式計算圖格。若 animationLoopSeconds 大於零，atlas 的影格進度改用年齡取餘數，使一顆長壽粒子可重複播放短動畫，例如玩家死亡光圈。

**設定、關聯與限制**　盤點修正，現有各層 textures 清單都是一張圖片，跨多張貼圖順序切換屬程式具備但目前預設未使用的能力；死亡光圈已有 0.25 秒圖格循環。animationLoopSeconds 影響 atlas 圖格，貼圖清單的選圖仍依整體壽命，兩者不應混為同一個循環時鐘。

[主要實作 ParticleManager.cpp 第 289 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L289)

### F167 粒子透明與加算混合

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每顆粒子繪製前依 IsAdditive 選 Alpha 或加算混合，並共用只讀深度狀態。煙霧可用一般透明覆蓋，火焰與電弧可加亮既有畫面；繪製後恢復原本的混色、深度、剔除與取樣器，避免影響後面的 UI 或模型。粒子目前在 HDR 世界內繪製。

**設定、關聯與限制**　參數位於 particles.json 的 additive，亮度經後處理可進入 Bloom。限制是 ParticleManager 依粒子容器順序逐顆畫，沒有透明粒子的背到前排序；重疊的 Alpha 粒子可能出現順序差異。這一點與 BulletManager 對半透明子彈的排序能力分開。

[主要實作 ParticleManager.cpp 第 287 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L287)

### F168 粒子掛接到物件或骨骼框架

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleEmitter 的 SetAttachmentTransform 會把局部到世界行列傳給每個層。繪製時，粒子保存的局部位置組成框架，再乘附件行列；近戰敵人的電極電弧會以骨骼算出的框架更新，讓效果跟隨電極位置與方向。一般未掛接粒子則直接使用世界位置。

**設定、關聯與限制**　此 API 由使用者持有及更新行列，沒有以骨骼名稱自動尋找附件的通用系統。粒子物理仍在其保存座標積分，因此附著模式下的速度及重力也在局部框架解讀。角色動作事件另一種做法是每幀更新發射位置，已發射粒子的跟隨行為會不同。

[主要實作 ParticleManager.cpp 第 336 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L336)

### F169 劍身兩點形成 Ribbon 軌跡

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　劍掛接完成後，UpdateTrail 在攻擊判定窗有效時，取得劍身起點與切先的世界位置並提交 AddSample。連續時間樣本各形成一對頂點，再以 Triangle Strip 連成帶狀表面，留下揮刀經過的位置。單幀跨過完整判定窗時也保留當幀樣本，不必等待下一幀仍開啟。

**設定、關聯與限制**　軌跡顯示採獨立物件，從實際劍姿勢取樣；設定在 sword_trails.json。至少兩個樣本才有可見帶面。它記錄繪製幾何，不用整條帶面做傷害判定，近戰命中仍由劍膠囊及動作窗口處理；暫停或 deltaTime 零時不新增樣本。

[主要實作 LucianSword.cpp 第 133 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L133)

### F170 依攻擊強度切換劍軌跡樣式

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　AddSample 依 HitStrength 尋找 Light、Medium 或 Heavy 對應的樣式，讓不同攻擊使用不同貼圖、混合、顏色、強度與壽命。樣式改變時不會把新樣本硬接到舊段，並可用 bladeStartRatio 決定帶面從刀身哪個位置開始，保留切先到指定刀根的範圍。

**設定、關聯與限制**　資料位於 assets/settings/sword_trails.json，由 LucianSwordTrailLoader 載入。傷害與軌跡共用攻擊強度分類，但軌跡強度不會再反向改變傷害。分身劍目前以 Light 樣式提交；若沒有對應有效樣式就不記錄，並受最大段數及每段點數容量限制。

[主要實作 LucianSwordTrail.cpp 第 140 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSwordTrail.cpp#L140)

### F171 劍軌跡補點、老化與斷線

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每個樣本保存年齡，Update 刪除超過樣式壽命的點；BuildVertices 以 CatmullRom 在樣本間補點，再按年齡插值顏色與 UV。AddSample 檢查同一 stream 前一個切先與新切先距離，超過 breakDistance 時建立新段，避免瞬移後拉出很長的連線。

**設定、關聯與限制**　設定包含 lifetimeSeconds、subdivisions、maxPoints、breakDistance、startColor、endColor 與 intensity，位於 sword_trails.json。補點增加顯示密度，不會補回未曾取樣的正確武器運動。不同 stream 分開連接，本體與多把分身可同時使用同一軌跡物件而不互串。

[主要實作 LucianSwordTrail.cpp 第 176 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSwordTrail.cpp#L176)

### F172 精準迴避反擊的多把分身劍

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　JustEvadeAttack 開始時關閉本體劍軌跡，可隱藏原劍並建立多個 Slash。每把分身有打散後的方位區域、隨機半徑、高度、開始時間與時長，更新時以 SmoothStep 進度及四元數插值生成姿勢，分別提交 stream 軌跡；反擊結束後關閉所有分身。

**設定、關聯與限制**　參數在 lucian.json 的 swordSlashes，包含 count、時間、半徑、高度、弧度與姿勢樣式。盤點修正，分身劍是視覺表現，沒有每把劍各自的命中 Collider；實際傷害由 JustEvadeAreaHit 事件對先前選取的敵人施加，詳見 F044。

[主要實作 LucianSwordSlashes.cpp 第 20 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSwordSlashes.cpp#L20)

### F173 電弧、蓄力、命中與爆炸特效

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　命名特效已由實際行為觸發。近戰敵人在電極播放 RobotElectricArc，蓄力及放電改用對應效果；Lucian 重攻擊在 Charge 階段用 Effect 事件開啟 ChargeFire；敵方子彈命中由 BulletManager 發 BulletHit，機器人死亡完成時在身體中心爆出 RobotExplosion。

**設定、關聯與限制**　外觀層配置集中於 particles.json，觸發時機則分散在敵人事件、lucian.json 動作事件及 bullet_styles.json 的 hitEffect。這個索引合併了多個具體預設，完整規格需連同 F156 至 F168 的元件能力閱讀。預設存在不代表可自由選單播放，仍需要對應使用端。

[主要實作 ParticleEffectPresets.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleEffectPresets.cpp#L191)
[近戰敵人放電效果](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L218) [死亡爆炸使用端](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L288) [子彈命中特效使用端](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Projectile/BulletManager.cpp#L195)


### F174 玩家死亡光圈、升空與淡出

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　死亡後 Lucian 停用輸入與身體、受傷及攻擊判定，關閉鎖定、射擊和循環事件。死亡動畫以當前姿勢轉場，UpdateDeathPresentation 用平滑進度向上位移、定時發出死亡光圈，尾段逐漸降低模型透明度。演出完成由關卡流程接手 Game Over。

**設定、關聯與限制**　資料位於 lucian.json 的 death 與 actions.Dead，粒子使用 particles.json 的 LucianDeath。死亡演出更新耳朵、裙子及裝備，但不再執行正常移動與重力。演出物件保留到重建關卡；致命傷與視覺結束是不同時點，透明度歸零後不等同一般敵人的延後刪除。

[主要實作 LucianAction_Dead.cpp 第 54 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dead.cpp#L54)

[死亡光圈設定](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/particles.json#L40)

# 第十章 碰撞、地形與移動解算

本章對應 F175 至 F193，檢查版本固定為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。這裡描述幾何、規則採否、通知及角色移動四個不同責任，沒有執行遊戲或宣稱已驗證所有邊界情況。

## 系統概觀與主要流程

CollisionSystem 在幀開始保存地形及角色起始位置。物件先移動並同步自己的 Collider，子彈提交本幀路徑，之後系統收集幾何接觸。各物件先透過 ResolveCollisions 決定採否與優先度，再通知接受的接觸及子彈結果，最後解算角色身體推擠。扣血與精準迴避屬於角色規則，沒有寫入通用幾何函式。

CharacterMovementComponent 負責角色膠囊和地形的水平、垂直與接地解算。EnvironmentSurfaceQuery 提供純表面查詢，供移動、Foot IK、地面表示及近戰 AI 共用。攻擊規則見第二章，敵人見第五章，鏡頭另有專用障礙查詢，見第六章。

## 目前支援的重疊配對

下表同樣適用反向順序。未列配對沒有實作，IsCollisionSupported 可區分此情況。

| 第一種形狀 | 可配對形狀 |
| --- | --- |
| Segment | Plane、Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Plane | Sphere、Capsule、AABB、OBB |
| Sphere | Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Capsule | Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Cylinder | Cylinder |
| AABB | AABB |
| OBB | OBB |

### F175 碰撞形狀資料

**實作狀態**　遊戲已接入。

**用途與行為**　以一致的 Collider 介面表示線段、平面、球、膠囊、直立圓柱、軸平行盒、有向盒、斜坡及四邊形，讓角色、攻擊與地形能共享幾何資料。

**觸發與處理流程**　建立者設定 type 及對應形狀欄位，Collider 另持有用途、啟用狀態及唯一 ID。複製形狀內容時保留目的 Collider 的識別，移動時則轉移識別，供接觸歷史追蹤。

**設定與關聯**　尺寸與世界座標由各物件同步，地形由關卡 JSON 或 building_colliders.json 建立；此項與 F177 的用途分類互相獨立。

**界線與限制**　有形狀資料不代表所有形狀都可互相判定。Capsule、Cylinder、OBB 等各有特定幾何假設，完整配對範圍見 F176。

**主要實作**　[Collider.h 第 9 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/Collider.h#L9)。

### F176 已支援形狀組合的重疊判定

**實作狀態**　遊戲已接入。

**用途與行為**　依兩個 Collider 的形狀，分派至既有幾何函式，統一回答目前是否重疊。這是戰鬥及 Trigger 的幾何基礎。

**觸發與處理流程**　IsColliding 先排除停用形狀，再按 enum 順序交換參數，使反向配對共用分支。IsCollisionSupported 可另外查詢該配對是否存在，避免把不支援和沒有接觸混為同一意義。

**設定與關聯**　規則寫在 Collider.cpp，實際公式集中於 CollisionGeometry；沒有按 JSON 擴充任意形狀演算法的能力。

**界線與限制**　Capsule 對盒體及圓柱等部分函式採近似法。Cylinder 與 OBB、AABB 與 OBB、Ramp 與 Ramp 等配對沒有實作，回傳 false；本章表格列出目前矩陣。

**主要實作**　[Collider.cpp 第 49 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/Collider.cpp#L49)。

### F177 碰撞用途與感測器分類

**實作狀態**　遊戲已接入。

**用途與行為**　把同樣的形狀區分為移動身體、受傷範圍、攻擊範圍、地形或感測區域，讓碰撞系統只處理需要的接觸。

**觸發與處理流程**　IsContactNeeded 允許 Trigger、Body 對 Body、Attack 對 Hurt。Collider::IsTrigger 另外把 Sensor 等類型視為觸發接觸。精準迴避感測球因此能接收攻擊接近事件，同時不成為一般受傷判定。

**設定與關聯**　kind 由角色與地形建立端設定；AttackSettings 隨攻擊 Collider 提交，尺寸和用途可分開修改。

**界線與限制**　用途分類只決定是否需要接觸，不直接扣血。敵我、無敵及是否接受通知仍由各物件的 ResolveCollisions 和通知處理決定。

**主要實作**　[CollisionSystem.cpp 第 45 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L45)。

### F178 碰撞進入、持續與離開通知

**實作狀態**　遊戲已接入。

**用途與行為**　讓同一對碰撞體可以區分剛接觸、接觸持續及分離，供 Goal、感測器或其他物件實作一次性與持續效果。

**觸發與處理流程**　CollisionSystem 保存物件 ID、Collider ID 及當幀形狀快照，比對前後接觸。已真正接受並通知過的接觸才有 Stay/Exit；Notify 再轉交 OnCollision 與相應 Trigger 回呼。

**設定與關聯**　歷史由 CollisionSystem 持有，場景清除時一起清除。每個物件以自己的回呼接收，沒有集中編寫每種遊戲效果。

**界線與限制**　SweptAttack 為單幀路徑接觸，不當成跨幀持續重疊。Exit 的另一物件可能已移除，接收端需遵守事件可能沒有對象實體的契約。

**主要實作**　[CollisionSystem.cpp 第 333 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L333)。

### F179 一般重疊查詢與物件去重

**實作狀態**　共用能力已實作，未找到遊戲端直接呼叫。

**用途與行為**　提供主動詢問某形狀目前碰到哪些世界物件的能力，查詢端可以指定忽略自己及是否包含 Trigger。

**觸發與處理流程**　Overlap 收集有效世界 Collider，逐一呼叫 IsColliding。符合條件時先在結果中搜尋持有者，只有尚未出現的物件才加入，避免一個物件多個 Collider 造成重複。

**設定與關聯**　參數 ignored 與 isTriggerIncluded 控制範圍；預設包含 Trigger，查詢形狀停用時直接回傳空集合。

**界線與限制**　這是可供呼叫端使用的共用查詢介面。查詢不會推擠、扣血或發送接觸事件，也沒有建立空間樹來加速整份物件列表。

**主要實作**　[CollisionSystem.cpp 第 660 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L660)。

### F180 地形線段查詢

**實作狀態**　遊戲已接入。

**用途與行為**　取得一條有限線段最先撞到地形的位置比例，供子彈阻擋、近戰隔牆檢查、敵人攻擊視線及無人機發射口使用。

**觸發與處理流程**　RaycastStage 取得地形快取，依 Quad、OBB、AABB、Cylinder、Ramp 分派線段幾何測試，把最小 hitT 寫回。呼叫端以線段起終點插值還原位置或判斷目標是否在牆後。

**設定與關聯**　地形 Collider 必須啟用、用途為 Stage 且非 Trigger。BeginFrame 期間快取共用，初始化或編輯階段可重新收集。

**界線與限制**　這個介面是無厚度線段，並未把子彈半徑擴張到地形。攝影機使用另一個會讀物件互動設定的 RaycastCameraBlock。

**主要實作**　[CollisionSystem.cpp 第 741 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L741)。

### F181 子彈移動路徑攻擊

**實作狀態**　遊戲已接入。

**用途與行為**　把球形子彈在一幀內走過的路徑納入命中判定，降低只看終點造成高速子彈漏過角色的問題。

**觸發與處理流程**　提交端建立 SweptAttack，含 Path、Radius、攻擊資料、CanHit、OnHit 及 OnComplete。CollisionSystem 對 Hurt/Sensor 候選擴張其半徑，再做線段對球、膠囊或圓柱測試，記錄 hitT。

**設定與關聯**　無人機發射物與 BulletManager 均提交到同一系統；CanHit 由各提交端限制陣營或可接受目標。

**界線與限制**　目標使用當幀最終姿勢的形狀，沒有同時計算目標移動軌跡。只有球、膠囊與直立圓柱候選進入這個 Sweep 分支。

**主要實作**　[CollisionSystem.cpp 第 422 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L422)；[CollisionSystem.h 第 42 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.h#L42)。

### F182 比較子彈的地形與角色命中順序

**實作狀態**　遊戲已接入。

**用途與行為**　防止子彈在本幀已撞到牆，卻仍對同一路徑更後方的角色造成傷害。

**觸發與處理流程**　提交端先用 RaycastStage 得到 IsHitStage 和 StageT。CollisionSystem 計算角色 hitT 後，若 hitT 大於或等於 StageT 就排除。兩者使用同一條 Path 的比例，無須在判定時重查地形。

**設定與關聯**　地形結果是 SweptAttack 的明確輸入契約；DroneProjectile 與 BulletManager 亦依這份結果決定回收及命中特效。

**界線與限制**　目前地形只測中心線，角色測試有擴張半徑，因此對牆角或薄邊緣的外觀接觸仍有近似誤差。相同位置時地形優先。

**主要實作**　[CollisionSystem.cpp 第 504 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L504)。

### F183 子彈選擇最近有效受傷目標

**實作狀態**　遊戲已接入。

**用途與行為**　讓一般子彈在一幀穿過多個角色時，只對最先接受命中的目標造成傷害，避免無意形成貫穿攻擊。

**觸發與處理流程**　收集各物件的採否結果後，CollisionSystem 逐顆掃描 pendingBySweep，找雙方都接受且非 Trigger 的最小 HitT。其他傷害命中被拒絕，位於首個命中之後的 Sensor 也被排除。

**設定與關聯**　先有各物件防禦、陣營及無敵的判斷，再選最近有效 Hurt，所以被拒絕的候選不會消耗該顆子彈。

**界線與限制**　同一距離的目標以物件 ID 穩定決定先後。這個策略沒有子彈穿透次數設定，若需要貫穿規則須另行改動。

**主要實作**　[CollisionSystem.cpp 第 584 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L584)。

### F184 接觸採否與通知優先序

**實作狀態**　遊戲已接入。

**用途與行為**　將幾何接觸、遊戲規則判斷與實際效果依序完成，使先處理的回呼不會改掉同幀尚未決定的幾何結果。

**觸發與處理流程**　Update 先複製 Collider 並收集所有接觸，再為每個物件建立事件列表，呼叫 ResolveCollisions 填入 IsAccepted 與 Priority。雙方接受後才通知，Exit 先行，其餘依雙方較高優先度穩定排序。

**設定與關聯**　精準迴避使用較高優先度；普通物件可採預設接受。OnHit、OnComplete 則在此輪接觸決定後呼叫。

**界線與限制**　這是單幀規則排程，沒有回滾整個遊戲世界。已採用的通知不因較早回呼要求移除而任意取消，與舊 README 的歷史描述有所差異。

**主要實作**　[CollisionSystem.cpp 第 545 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L545)。

### F185 角色水平推擠與位移分配

**實作狀態**　遊戲已接入。

**用途與行為**　處理角色身體互相重疊及一幀互換位置的情況，避免玩家與敵人直接穿過彼此。

**觸發與處理流程**　BeginFrame 保存起始位置；ResolveBodyPushes 以 X 軸排序篩候選、檢查高度重疊與水平圓周，最多迭代八次。修正量經 ConstrainBodyPush 限制地形，再一次套用到各角色並同步裝備。

**設定與關聯**　bodyPushWeight 來自各角色 movement。零值不分得正權重接觸的修正，兩者都為零則撤銷自己接觸後的移動。

**界線與限制**　盤點修正。正權重直接按 weight 比例分配修正，較大值在公式中會移動較多。編輯器提示卻稱較大較不易被推，兩者存在靜態不一致，未經執行驗證。

**主要實作**　[CollisionSystem.cpp 第 112 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L112)；[CharacterMovementComponent.cpp 第 597 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L597)。

### F186 角色膠囊水平阻擋與滑牆

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色的水平要求速度受到平台、圓柱及斜坡側面的限制，同時保留沿牆面滑行的分量。

**觸發與處理流程**　ResolveHorizontalMovement 先預計位移並嘗試跨段差；若撞牆，把接觸法線投影到水平面，再移除朝牆的速度分量。用剩餘速度重算位移，必要時以穿入深度與 SkinWidth 再推出。

**設定與關聯**　角色膠囊依模型界限與 Transform 建立，地形來自 StageCollisionData。攻擊前進、閃避與一般移動均可沿用此入口。

**界線與限制**　這是角色專用的運動解算，沒有剛體角速度、摩擦材質或動量交換。接觸近似品質會受幾何形狀及細分時間步影響。

**主要實作**　[CharacterMovementComponent.cpp 第 395 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L395)。

### F187 垂直移動、地面與天花板碰撞

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色落在表面、向上跳時被天花板阻擋，並在垂直位移後處理側壁穿入。

**觸發與處理流程**　ResolveVerticalMovement 先累加垂直位移，向上時檢查天花板並清零垂直速度；下降時從地面、平台與可走斜坡找高度，把角色放到選定表面並設為接地。

**設定與關聯**　此流程共用 Collider 幾何與表面查詢，天花板間距及容許高度是演算法常數；動作可另要求特定垂直速度。

**界線與限制**　這套高度處理按已支援地形形狀運作，沒有任意三角網格碰撞。實際跨負高度平台等邊界情況，仍需在遊戲內另做確認。

**主要實作**　[CharacterMovementComponent.cpp 第 451 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L451)。

### F188 重力與接地探測

**實作狀態**　遊戲已接入。

**用途與行為**　統一維護角色垂直速度及目前是否站在地面，供跳躍、落地動畫、AI 與 Foot IK 判斷。

**觸發與處理流程**　Update 在可受重力時以 Gravity 乘細分時間累加 Y 速度；UpdateGroundProbe 在未上升且尚未接地時搜尋腳邊上下範圍，取有效最高表面並清零 Y 速度。每幀另記錄剛落地事件。

**設定與關聯**　Gravity 來自各角色 movement；接地探測距離與碰撞皮層由 MovementStep 的固定常數定義。

**界線與限制**　初始化時首次接地不當作落地事件。滯空速度覆寫為零時會略過一般吸地，擊退則可優先解除該覆寫並繼續重力。

**主要實作**　[CharacterMovementComponent.cpp 第 514 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L514)；[CharacterMovementComponent.cpp 第 668 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L668)。

### F189 低段差跨越

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色在不跳躍的情況下跨上或跟隨高度差較小的平台，減少腳尖碰到低障礙就完全停止的情況。

**觸發與處理流程**　水平位移時 TryStepMovement 從原高度上下 kMaxStepHeight 搜尋表面，確定高度差可接受後暫時抬升或下降，再檢查側壁及上方空間；失敗時恢復水平預計位置。

**設定與關聯**　目前 kMaxStepHeight 為 0.3，平台及斜坡一般使用複數支持點，低段差與圓柱具有較寬鬆的支撐特例。

**界線與限制**　盤點修正。README 歷史章節寫過 0.1，目前 Header 常數是 0.3。這是角色位移補正，沒有自動生成抬腳跨階的動畫。

**主要實作**　[CharacterMovementComponent.cpp 第 351 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L351)；[CharacterMovementComponent.h 第 16 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.h#L16)。

### F190 可走斜坡跟隨與陡坡滑落

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色貼合可行走斜坡，遇到過陡表面時沿下坡方向滑落，避免站在近乎垂直的斜面。

**觸發與處理流程**　FindWalkableRampGround 依法線及支持點判斷可走表面。ApplySteepRampSlide 對過陡且接近腳下的斜坡，把向下向量投影到面上，轉成滑落速度，再使用同一水平與垂直解算。

**設定與關聯**　目前法線常數分別含 cos45° 的接地門檻及 cos50° 的陡坡門檻，滑落速度為程式固定值；查詢使用 Ramp 幾何。

**界線與限制**　盤點修正。README 歷史中的 65 度描述與目前常數不同。這套邏輯沒有一般材質摩擦係數，也未將所有任意網格當成斜坡。

**主要實作**　[CharacterMovementComponent.cpp 第 552 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L552)。

### F191 物理細分時間步

**實作狀態**　遊戲已接入。

**用途與行為**　在幀時間較長時將角色位移拆成多次小步，降低直接跨過牆壁、天花板或落腳表面的風險。

**觸發與處理流程**　Update 把可積分的時間限制在 0.25 秒，依 1/120 秒上限計算步數，每一步重新執行水平、垂直、斜坡與接地處理。擊退衰減與回軌修正也在子步中計算。

**設定與關聯**　kMaximumFrameSeconds 與 kPhysicsStepSeconds 是程式演算法常數。動作、動畫及世界時間仍由外層更新安排。

**界線與限制**　此項是角色運動的細分，沒有把整個遊戲改為固定更新率；超過 0.25 秒的時間不會全部補算，也不能保證所有極高速與薄牆情形完全不穿透。

**主要實作**　[CharacterMovementComponent.cpp 第 758 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L758)。

### F192 動作期間的崖邊限制

**實作狀態**　遊戲已接入。

**用途與行為**　讓指定的接地動作在前方沒有支撐時停止前進，避免攻擊推進等位移把角色直接送下懸崖。

**觸發與處理流程**　Update 接受 canFallOffLedge。禁止落下且原本接地時，完成小步後再往移動方向前探 0.15，若接地探測失敗，就撤銷該小步的位置、速度與滑坡速度並維持接地。

**設定與關聯**　動作 Phase 的 IsLedgeFallAllowed 經動作移動流程傳入；擊退或受控升空時可強制允許離邊。

**界線與限制**　這是預測點的支撐判斷，不包含攀緣、抓邊或翻越。一般移動是否允許掉落由呼叫端決定，沒有對所有移動無條件套用。

**主要實作**　[CharacterMovementComponent.cpp 第 764 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L764)。

### F193 共用表面高度與法線查詢

**實作狀態**　遊戲已接入。

**用途與行為**　在指定 XZ 與高度範圍內找出最高有效上表面，供腳部 IK、著地點、AI 探路及角色支撐共用。

**觸發與處理流程**　FindSurface 遍歷 WalkableSurfaces、Platforms 及 Ramps，對四邊形、OBB、直立圓柱與斜坡計算位置、Height、Normal。建築的盒與斜坡先轉成同一組地形資料，因此不用另寫查詢。

**設定與關聯**　呼叫端給 minY、maxY 及最低法線 Y。關卡簡單地形由配置建立，建築複合形狀另由 building_colliders.json 指定。

**界線與限制**　它回傳可查到的上表面，沒有骨架或角色狀態，也沒有任意模型三角形查詢。多點支持是另外的輔助函式，FindSurface 本身使用指定位置。

**主要實作**　[EnvironmentSurfaceQuery.cpp 第 84 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/EnvironmentSurfaceQuery.cpp#L84)；[StageBuildingCollisionLoader.cpp 第 59 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Terrain/StageBuildingCollisionLoader.cpp#L59)。

# 第 11 章　場景、關卡與遊戲流程

本章涵蓋 F194 至 F207。入口由 `SceneManager` 擁有當前場景並安排安全切換。`GameScene` 組合 `GameplayStage` 與 UI，Stage 再協調物件配置、Area 與勝敗流程。物件、碰撞與相機仍由 Game 的共用系統持有，切場景時會清掉舊世界。

主要流程為 Title 接受開始輸入，呈現 Loading，背景預載與主執行緒初始化，進入 Game，再依 Goal 或死亡進入勝利演出或 Game Over。勝利確認後前往 Result，Result 可回 Title。Area 只決定當前設定，沒有獨立載入另一個地圖。

本章的移動模式與第 01 章的角色移動、第 06 章的鏡頭、第 10 章的地形解算一起運作。勝利動畫及死亡畫面分別連接第 07、09、12、13 章。所有敘述均為固定快照的靜態核對，未進行實機遊玩驗證。

### F194 Title 標題場景

**實作狀態** 遊戲已接入。

**用途與流程** 遊戲啟動後以 Title 作為進入點。`TitleScene::Initialize()` 初始化基底並載入標題背景，然後要求 Game 播放設定中的背景音樂；任一步失敗會回傳錯誤。`Update()` 讀取操作層的 Quit 與 StartGame，退出要求交給 Game，開始要求交給 SceneManager 排入 Game 場景切換。

**設定與界線** 背景及音樂名稱來自 `assets/settings/scene_flow.json`。本快照以背景圖與輸入流程構成標題場景，沒有看到獨立的標題選單導航或開始按鈕長篇演出。場景切換仍延後到安全更新位置，按下開始不會直接在 Title 回呼內銷毀自己。

**主要實作** [Title 初始化及操作](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Scenes/TitleScene.cpp#L9)

### F195 Game 遊戲場景

**實作狀態** 遊戲已接入。

**用途與流程** `GameScene::Initialize()` 建立遊戲 UI，透過 Stage 建立關卡並取得初始光照；之後 `Update()` 只協調 Stage 規則及光照變更，物件移動與碰撞由 Game 排程。`DrawUI()` 在本幀碰撞、死亡與刪除已完成後，讀取玩家體力、鎖定、操作提示及關卡流程狀態，交給 UIManager。

**設定與界線** 關卡來源由 GameplayStage 保存，既可讀檔，也能承接重試或編輯器提供的配置。此場景沒有自己另存一份角色或碰撞集合，故追查物件行為應到 ObjectManager。遊戲、勝利、Game Over 使用不同更新分支，避免演出期間仍接受一般戰鬥操作。

**主要實作** [GameScene 的初始化與排程](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Scenes/GameScene.cpp#L18)

### F196 Result 結果場景

**實作狀態** 遊戲已接入，內容範圍較小。

**用途與流程** 勝利演出結束並確認後，SceneManager 建立 `ResultScene`。初始化沿用共用背景建立流程，讀取 Result 背景；更新時監看 Pause 操作訊號，收到後要求回到 Title。它和 Title 使用同一套場景基底及安全切換規則，背景大小會沿用基底的畫面更新處理。

**設定與界線** 背景素材由 `scene_flow.json` 提供。盤點修正　此處的「結果場景」只證實結果背景與返回流程，沒有看到本專案已在 Result 統計分數、連段、時間或敵人擊破數。不能把另一個 DxLib 專案的結算功能套用到這個 V2。

**主要實作** [Result 背景與返回 Title](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Scenes/ResultScene.cpp#L9)

### F197 安全位置套用場景切換

**實作狀態** 遊戲已接入。

**用途與流程** `ChangeScene()` 只保存下一個場景要求，Game 下一次更新邊界才呼叫 `ApplyPendingScene()`。切換時先取消並回收預載工作，清除舊世界與當前場景，再準備新場景；成功初始化後才交給 `m_CurrentScene`。這讓物件或 UI 回呼可以要求切場景，而不在正在走訪自身時被釋放。

**設定與界線** 支援以場景名稱建立固定種類，也支援交入已建構的具體 Scene。初始化失敗會清理半成品並保存錯誤，沒有保留舊世界回復。這項保證是場景與物件生命週期安排，並未提供通用 Undo、場景堆疊或無縫跨地圖串流。

**主要實作** [切換要求與實際套用](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/SceneManager.cpp#L61)

### F198 背景預載與 Loading 畫面

**實作狀態** 遊戲已接入。

**用途與流程** 需要預載的場景會先保持 Preparing 狀態，至少讓 Loading 畫面 Present 一次，再啟動 `BeginPreload()`。背景工作讀關卡並準備模型、貼圖等共用資源，主執行緒以非阻塞狀態查詢等待完成，接著執行貼圖 Command List 並初始化場景。讀取錯誤可交由 Loading 畫面顯示。

**設定與界線** Loading 素材由 `scene_flow.json` 提供，工作本體由目標場景的 `PreloadResources()` 定義。盤點修正　並非所有初始化都搬到背景，世界物件建立仍在主執行緒；取消也需等待背景工作結束及收尾，之後才能釋放相關對象。詳細分工見 F257。

**主要實作** [先呈現 Loading 再開始預載](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/SceneManager.cpp#L61)

### F199 關卡 JSON 載入、驗證與建立

**實作狀態** 遊戲已接入，Debug 與 Release 共用。

**用途與流程** `SceneDefinitionLoader::Decode()` 把關卡資料轉成 SceneDefinition，檢查格式版本、物件 ID、唯一且啟用的玩家、相機、Profile 引用與 Area 範圍。成功後，`SceneDefinitionApplier::CreateObjects()` 先建立地形與玩家，再建立依賴玩家的敵人與 Goal，最後加入著地點提示並登錄世界集合。

**設定與界線** 關卡位於 `assets/stage/*.json`，包含物件 Transform、類型參數、外觀及區域設定。錯誤會使關卡建立失敗並保留原檔。讀取器有明確驗證，但不應推定每層 JSON 都使用同一個未知鍵檢查策略；新增物件種類仍須擴充型別與建立分支。

**主要實作** [配置驗證](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Definition/SceneDefinitionLoader.cpp#L346) 與 [依順序建立物件](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Definition/SceneDefinitionApplier.cpp#L277)

### F200 Area 選擇與重疊優先順位

**實作狀態** 遊戲已接入。

**用途與流程** `StageAreaController::Update()` 以玩家世界位置逐一檢查 Area 的 AABB，上下界都包含邊界。玩家同時位於多個範圍時選優先順位較高者，同順位採定義順序較後的 Area。只有選擇改變，或控制器被 Reset 時，才回傳新的設定組合，降低每幀重複套用。

**設定與界線** `stageAreas` 提供範圍與 priority，範圍外會回到關卡預設移動與 Profile。偵測依玩家原點，沒有用玩家整個 Capsule 判定，也沒有區域權重混合或自動淡入淡出。編輯配置時會重設選擇，讓同一區域內的設定修改仍能重新生效。

**主要實作** [Area 範圍與優先順位選擇](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Stage/Area/StageAreaController.cpp#L9)

### F201 Area 切換攝影機與光照 Profile

**實作狀態** 遊戲已接入。

**用途與流程** Area 選定後，控制器依 cameraProfileId 與 lightingProfileId 找設定，未指定時使用關卡預設。`GameplayStage::ApplyPlayerAreaSettings()` 先把相機設定交給 CameraManager 驗證套用，再把移動設定交給玩家，並把光照資料回傳給 GameScene。若相機套用失敗，會重設區域選擇並保留現狀。

**設定與界線** Profile 在同一關卡 JSON 定義，可被多個 Area 共用。光照設定的交接本身直接採用新值，沒有通用的跨 Profile 漸變器；攝影機位置的平滑效果仍由相機控制器內部跟隨規則提供。Area 也不會自動啟動另一個場景或重新載入素材。

**主要實作** [Area 設定的實際套用](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Stage/GameplayStage.cpp#L131)

### F202 Free3D 自由三維場景移動

**實作狀態** 遊戲已接入。

**用途與流程** Free3D 將前後左右輸入換成以攝影機為基準的世界水平向量。`BuildMoveDirection()` 優先使用 CameraManager 提供的移動 Yaw，否則取相機視線在水平面的方向，再合成前後與左右分量，交給移動元件。選用 Yaw 可避免相機追蹤落後造成移動左右軸偏斜。

**設定與界線** `movementSettings.mode` 選 Free3D，相機基準還受玩家偏好影響。盤點修正　名稱中的 3D 指可在三維場景的地面平面自由移動，角色仍受跳躍、重力及地形限制，沒有因此取得自由飛行。極端俯視時也會保留有效的水平前方基準。

**主要實作** [攝影機基準移動方向](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayableCharacterBase.cpp#L73)

### F203 SideAxis 側視軸向移動

**實作狀態** 遊戲已接入。

**用途與流程** `ConstrainAreaDirection()` 在 SideAxis 模式取設定的 MoveAxis，去掉垂直分量並正規化，把輸入投影到該軸，再依正負值輸出左右方向。這讓角色在指定水平軸前後移動，跳躍與落地仍交給共用物理流程，適合配合固定側視相機形成橫向段落。

**設定與界線** Area 的 `moveAxis` 定義可走方向，相機角度另由 Camera Profile 設定。此步以正負方向輸出，投影量不直接保留成軸向速度；實際速度仍由動作及移動輸入機制決定。無效或接近零長度的水平軸會得到零方向，配置應先通過讀取驗證。

**主要實作** [SideAxis 的方向限制](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L832)

### F204 TopDown2D 俯視移動模式

**實作狀態** 遊戲已接入，模式行為須與相機設定組合。

**用途與流程** 玩家在非 Free3D 模式直接以輸入的 X 與 Z 作世界水平移動基準，TopDown2D 不再把方向乘上自由鏡頭朝向。移動元件對此模式保留完整水平向量，讓角色可在俯視畫面的平面上移動，無人機則使用對應 2D 瞄準規則。垂直位置仍由角色動作及地形解算管理。

**設定與界線** 在 Area 設定 TopDown2D，另選適合的俯視 Camera Profile。盤點修正　這個模式沒有獨立的 2D 物理世界，也不會只靠模式名稱自動把鏡頭放到正上方。需要逐一核對相機、角色與無人機設定才能判斷實際遊玩效果。

**主要實作** [非 Free3D 的水平輸入處理](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayableCharacterBase.cpp#L73)

### F205 Rail 軌道移動與回軌修正

**實作狀態** 遊戲已接入。

**用途與流程** Rail 以 RailAxis 限制移動方向，並可使用 RailPoint 作為軌道上的參考點。`CalculateAreaRailCorrection()` 把角色位置投影回水平直線，按指數追蹤率求這幀的修正量；更新流程把修正換成速度，走相同牆壁與地形解算，降低直接改 Transform 穿過障礙的風險。

**設定與界線** Area 提供 `railPoint`、`railAxis`、回軌開關及速度，未啟用時只保留方向限制。現有軌道是水平直線，沒有曲線路徑、節點序列或沿軌道高度變化。某些專屬動作會自行決定是否套用回軌，不能假設所有攻擊都受同一修正。

**主要實作** [軌道投影與平滑修正](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L850)

### F206 Goal 觸發勝利演出與前往 Result

**實作狀態** 遊戲已接入。

**用途與流程** `ProcessConditions()` 查已配置 Goal 的玩家接觸狀態，生存玩家符合時啟動 `BeginVictory()`。流程先確認角色可播放指定素材，要求相機與角色開始演出，再降低 BGM 音量並播放勝利音效。演出更新使用實時間，等角色、相機與音效全數結束才進入等待確認，下一次確認輸入要求切換 Result。

**設定與界線** `victory.json` 定義動畫、相機、音效及 BGM Ducking。轉入等待確認的當幀不接受確認，避免同一次按下直接跳過。玩家死亡優先於 Goal，演出開始前若必要對象失效會拒絕，沒有另外的通關存檔或章節解鎖流程。

**主要實作** [Goal、勝利與確認流程](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Stage/Flow/StageFlowController.cpp#L35)

### F207 Game Over、重試與返回標題

**實作狀態** 遊戲已接入。

**用途與流程** 玩家體力歸零後仍先更新死亡演出，StageFlowController 確認演出完成才設為 GameOver。GameScene 此時停止一般戰鬥分支，使用上下輸入選 Retry 或 Title。Retry 以目前配置與來源路徑建立新的 GameScene，沿正常安全切換清空世界並重新建立；Title 則切回標題。

**設定與界線** 文字與版面在 `game_ui.json.gameOver`。選單會等待確認鍵先放開才啟用，避免致死或上一段輸入誤選。重試沿用當前作者配置，沒有恢復死亡瞬間的所有執行狀態，也沒有檢查點、消耗品或持久進度系統。

**主要實作** [Game Over 操作與重建](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Scenes/GameScene.cpp#L70)

# 第十二章 HUD、暫停與玩家設定

本章涵蓋 F208至F225。HUD 由 GameScene 組合當前玩家與關卡狀態，交給 GameUIManager 顯示；暫停與偏好由 Game 統一協調。這些遊戲功能在 Debug 與 Release 共用。

一般畫面的主要流程為讀取玩家狀態、收集操作提示、更新鎖定框，再依勝利／Game Over／一般遊戲分支繪製。暫停流程則先將輸入切成 Menu，略過世界更新，再處理選項、Photo Mode 及保存。戰鬥條件參見第二章，鎖定選擇參見第四章，著地表面查詢參見第十章。

### F208 玩家體力顯示

**實作狀態**　遊戲已接入

**用途與流程**　讓玩家直接看見目前與最大體力。GameScene 從目前玩家取得 Health／MaxHealth，交給 GameUIManager，再由 HealthUI::Draw 組成 HP 數字文字並提交 TextRenderer。

**設定位置**　assets/settings/game_ui.json 的 health 控制位置、字級、顏色與文字陰影；UI 依參考解析度等比例縮放。

**關聯與限制**　目前呈現是數字文字，沒有額外的血條、受傷延遲條或回復動畫。勝利與 Game Over 畫面使用自己的顯示分支；體力的實際扣減由角色戰鬥系統負責，UI 不修改數值。

**主要實作**　[Source/UI/HUD/HealthUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/HealthUI.cpp#L13)

### F209 依動作規則顯示操作提示

**實作狀態**　遊戲已接入

**用途與流程**　提示目前按鍵會觸發哪個動作。GameScene 收集 Lucian 的 ActionHints；LucianActionController::GetActionHints 使用與正式輸入相同的接續規則、開始條件及緩衝窗口，選出能立即開始或可接受先行輸入的動作。

**設定位置**　提示文字、版面、行距與顏色來自 assets/settings/action_hints.json；動作條件來自 lucian.json。

**關聯與限制**　提示查詢不消耗跳躍次數或先行輸入。只提供已列入 HintId 對應的動作，並非每個內部狀態都有提示；角色無法接受操作時清空提示。

**主要實作**　[Source/Object/Character/Lucian/Action/LucianAction_Hints.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Hints.cpp#L42)

### F210 提示與實際按鍵共用對應資料

**實作狀態**　遊戲已接入

**用途與流程**　避免畫面文字與實際控制配置分離。ActionHintsUI::Draw 對每個提示呼叫 InputActions::GetBindingSources，再由 AppendBinding 組成鍵盤、滑鼠或手把名稱；持續操作會額外附上長按文字。

**設定位置**　action_hints.json 的 inputNames、bindingPrefix、bindingSeparator、bindingSuffix 與 holdSuffix 決定顯示方式。

**關聯與限制**　同一操作的多個有效來源可以一起列出。目前沒有玩家重新綁定按鍵的介面，也沒有依最後使用裝置只顯示一套圖示的判定；本項是共享對應表的文字顯示能力。

**主要實作**　[Source/UI/HUD/ActionHintsUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/ActionHintsUI.cpp#L30)

### F211 未鎖定目標的候選框

**實作狀態**　遊戲已接入

**用途與流程**　在尚未鎖定時顯示下一個可能選取的敵人。GameScene 傳入 LockOnCandidatePosition；LockOnUI::Draw 在沒有正式鎖定位置時採用候選位置，再以 Camera::ProjectToScreen 換成畫面座標。

**設定位置**　game_ui.json 的 lockOn 提供貼圖、起始尺寸與顏色；候選選擇規則則由 F057至F065 的鎖定系統管理。

**關聯與限制**　候選框只是選敵結果的視覺提示，不負責查找敵人，也不保證敵人沒有被牆遮住。投影失敗便不繪製，畫面外目標的邊緣指示仍是 TODO。

**主要實作**　[Source/UI/HUD/LockOnUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/LockOnUI.cpp#L38)

### F212 鎖定框的尺寸旋轉與變色演出

**實作狀態**　遊戲已接入

**用途與流程**　提供鎖定成功與換目標的視覺回饋。LockOnUI::Update 偵測 targetId 改變時歸零計時，Draw 將時間除以 AnimationSeconds，線性插值尺寸、顏色與旋轉角度，最後以中心 Pivot 繪製 Sprite。

**設定位置**　game_ui.json 的 startSize、lockedSize、startColor、lockedColor、rotationDegrees 與 animationSeconds 控制表現。

**關聯與限制**　同一目標持續鎖定不會每幀重播。剛鎖定而 Update 尚未收到新 ID 的一幀先採起始樣式，避免直接跳到完成外觀。UI 演出不改變角色轉向或攝影機鎖定。

**主要實作**　[Source/UI/HUD/LockOnUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/LockOnUI.cpp#L26)

### F213 精準迴避成功提示

**實作狀態**　遊戲已接入

**用途與流程**　玩家成功精準迴避時顯示 JUST EVADE。角色保存訊息剩餘時間，GameScene 將 IsJustEvadeMessageVisible 傳入 UI，GameUIManager::Draw 在一般 HUD 分支內以置中文字輸出。

**設定位置**　lucian.json 的 justEvade.messageSeconds 控制持續時間；game_ui.json 的 justEvade 控制字級與垂直位置。

**關聯與限制**　成功判定及同一次迴避去重由 F042 負責。文字本身目前寫在程式內，並未從設定檔取得；此處字級直接使用設定值，沒有與 HealthUI 相同的 reference scale 乘法。

**主要實作**　[Source/UI/HUD/GameUIManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/GameUIManager.cpp#L103)

### F214 玩家下方的著地點表示

**實作狀態**　遊戲已接入

**用途與流程**　幫助辨識空中角色下方可能落到的表面。PlayerGroundIndicator::Update 從玩家位置向下查詢表面，限定最高搜尋位置在腳下附近，選出範圍內最高表面；角色離地且高度達門檻才開始顯示。

**設定位置**　assets/settings/ground_indicator.json 的 searchDepth、surfaceTolerance、minimumVisibleHeight 與 texture 決定搜尋及圖案。

**關聯與限制**　玩家死亡、查無表面或已接地時隱藏或開始淡出。搜尋使用 EnvironmentSurfaceQuery，涵蓋已登錄的地形表面；這是腳下位置提示，不是完整預測水平慣性後的未來落點。

**主要實作**　[Source/Object/Character/PlayerGroundIndicator.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayerGroundIndicator.cpp#L115)

### F215 著地點貼地與淡入淡出

**實作狀態**　遊戲已接入

**用途與流程**　讓腳下標記貼合斜面並平順出現。Update 保存 SurfaceHit 的位置與法線，加上 SurfaceOffset 避免深度重疊，再依顯示狀態推進不透明度；Draw 以法線建立切平面，把圖案轉到該表面。

**設定位置**　ground_indicator.json 的 diameter、surfaceOffset、fadeInSeconds、fadeOutSeconds、color 與 rotationRadiansPerSecond 控制外觀。

**關聯與限制**　圖案角度按時間旋轉，不跟角色每次轉身一同旋轉。標記仍接受場景深度遮擋；無表面時不繪製一般腳下圈，二段跳殘留圓圈則另行管理。

**主要實作**　[Source/Object/Character/PlayerGroundIndicator.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayerGroundIndicator.cpp#L142)

### F216 二段跳位置圓圈

**實作狀態**　遊戲已接入

**用途與流程**　把二段跳的發生位置留在空間中。PlayerGroundIndicator::Update 偵測 HasDoubleJumpedThisFrame 的開始邊緣，以 GetJumpStartPosition 建立 JumpCircle；之後逐一增加年齡並刪除超過壽命的圈。

**設定位置**　ground_indicator.json 的二段跳圓圈尺寸、出現時間及存活時間等欄位控制擴張與消失。

**關聯與限制**　Draw 使用建立時的世界座標與高度，因此不追蹤角色或地面。角色死亡會清除所有圈；圓圈只有視覺用途，不提供平台、二段跳回復或任何碰撞效果。

**主要實作**　[Source/Object/Character/PlayerGroundIndicator.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayerGroundIndicator.cpp#L130)

### F217 暫停與恢復遊戲

**實作狀態**　遊戲已接入

**用途與流程**　Game::UpdatePauseMenu 在 Game 場景收到 Pause 輸入時開啟選單。Game 將該幀判為 isPauseFrame，略過角色、子彈、碰撞及一般世界推進；Resume 關閉選單並恢復 BGM Ducking。

**設定位置**　暫停的操作對應來自 InputActions，選單資料由 assets/settings/pause_menu.json 載入。

**關聯與限制**　開啟及關閉選單的當幀同樣停止世界，並改用 Menu 輸入模式，避免一次按下同時攻擊或跳躍。聲音管理與必要 UI 仍更新；這不是將整個主迴圈或渲染停止。

**主要實作**　[Source/Core/Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L297)

### F218 暫停選單的選擇返回與確認

**實作狀態**　遊戲已接入

**用途與流程**　PauseMenu 使用 MainMenu、Options、PhotoMode 與確認畫面等狀態。上下移動選擇並循環，確認執行 Photo、Options、Resume 或 Title；返回標題與重設都先進入預設否的確認畫面。

**設定位置**　pause_menu.json 提供選單版面與各選項範圍，實際按鍵由 InputActions 的 Menu 系列操作供應。

**關聯與限制**　選單以按下邊緣推進，目前未見長按自動重複捲動。Pause 鍵在多數子頁可直接回遊戲；Photo Mode 的 Pause／Back 先回主選單。Title 確認成功後由 Game 預約場景切換。

**主要實作**　[Source/UI/Pause/PauseMenu.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/Pause/PauseMenu.cpp#L47)

### F219 Photo Mode 自由攝影機

**實作狀態**　遊戲已接入

**用途與流程**　從暫停主選單要求 BeginPhoto，Game 交給 CameraManager 建立獨立 FreeCameraController，成功後才切換 PhotoMode。世界維持暫停，UpdatePhotoMode 只以實時間更新相機，支援移動、升降與旋轉。

**設定位置**　pause_menu.json 的 photoCamera 提供自由鏡頭設定，操作使用共用 CameraMove／CameraLook 等輸入。

**關聯與限制**　離開時 EndPhotoMode 還原原本相機。Debug 的 F1 編輯模式啟用時會拒絕 Photo Mode，避免兩個自由鏡頭狀態交疊。此模式沒有實作截圖檔案儲存或攝影濾鏡介面。

**主要實作**　[Source/Camera/CameraManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraManager.cpp#L312)

### F220 Photo Mode 隱藏與顯示 HUD

**實作狀態**　遊戲已接入

**用途與流程**　在 PhotoMode 中收到 MenuToggleHud 便反轉 m_IsHudVisible。Game::Draw 以此值決定是否繪製場景 UI，PauseMenuView 在 HUD 隱藏時也略過攝影模式的標題及操作說明。

**設定位置**　預設鍵盤 H 與手把 Y 經 InputActions 轉成操作；顯示狀態保存在本次 PauseMenu 生命週期中。

**關聯與限制**　關閉或重新開啟暫停選單會恢復顯示。著地點屬於較早繪製的 World Overlay，沒有被同一個 HUD 條件包住，可能仍留在照片構圖內；此差異需與一般螢幕 HUD 分開理解。

**主要實作**　[Source/UI/Pause/PauseMenu.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/Pause/PauseMenu.cpp#L55)

### F221 攝影機偏好設定

**實作狀態**　遊戲已接入

**用途與流程**　Options 的 Camera 頁從 PreferenceBinding 表建立項目，包含 VIEW MOVE + AUTO ROTATE、搖桿與滑鼠各自的 X／Y 反轉及感度。修改後先提出 proposed 設定，再由 Game::ApplyPlayerPreferences 驗證並交給 CameraManager。

**設定位置**　項目範圍與步距來自 pause_menu.json，玩家選擇存於 config/player_preferences.json 的 camera。

**關聯與限制**　這些是玩家倍率及控制偏好，不覆寫關卡 Camera Profile 的作者原值。切換或還原遊戲控制器時仍重新套用偏好；與 F092 的鏡頭操作機制共用同一實作。

**主要實作**　[Source/Core/Preferences/PlayerPreferences.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Preferences/PlayerPreferences.cpp#L17)

### F222 主音量 BGM 與 SE 選項

**實作狀態**　遊戲已接入

**用途與流程**　Audio 頁提供 MasterVolume、BgmVolume 與 SeVolume。選單左右調整後回傳 PreferencesChanged，Game 將三個值交給 SoundManager，既有音源會透過音量重新套用路徑反映變更。

**設定位置**　pause_menu.json 的 options 定義合法範圍與步距，player_preferences.json 的 audio 保存玩家值。

**關聯與限制**　BGM 與 SE 是分類倍率，還會與每個音效本身的設定音量及主音量相乘。暫停時額外的 BGM Ducking 另行套用，選項不會直接取消 Ducking。音效底層詳見第十三章。

**主要實作**　[Source/Core/Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L692)

### F223 陰影品質與裙子運動方案選項

**實作狀態**　遊戲已接入

**用途與流程**　Display 頁提供 OFF／LOW／STANDARD／HIGH 陰影品質及 CLOTH／BONE 裙子運動方案。陰影先由 ShadowMapPass 驗證並建立需要的資源；裙子選擇在世界更新前交給玩家，切換到對應模擬方案。

**設定位置**　選項對應表位於 PlayerPreferences，範圍由 pause_menu.json 定義，結果存入偏好檔的 display。

**關聯與限制**　陰影值 -1 可繼承作者品質，選單顯示時再換成實際值。陰影資源套用失敗時整筆 proposed 偏好不採用。裙子方案只選擇已實作模擬，沒有更換裙子模型。

**主要實作**　[Source/Core/Preferences/PlayerPreferences.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Preferences/PlayerPreferences.cpp#L14)

### F224 設定頁切換與重設

**實作狀態**　遊戲已接入

**用途與流程**　Options 可用上一頁／下一頁切換 Camera、Audio、Display；頁面到邊界時以 clamp 停住。Reset Item 與 Reset Page 會進確認畫面，同意後將單項或整頁還原為 PlayerPreferencesData 的中性預設值。

**設定位置**　操作分別對應 Q／E 或 LB／RB、R 或 Y、T 或 X；欄位值與有效區間仍由共用 Binding 及 Option 表管理。

**關聯與限制**　重設不等於重新讀取作者 JSON，也不刪除偏好檔。重設後仍以 PreferencesChanged 走正式套用，成功才標記待保存；重設頁面不影響其他頁的設定。

**主要實作**　[Source/UI/Pause/PauseMenu.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/Pause/PauseMenu.cpp#L111)

### F225 本機玩家偏好保存

**實作狀態**　遊戲已接入

**用途與流程**　初始化時 PlayerPreferences::Load 解析 config/player_preferences.json；選項修改成功後 Game 只標記 dirty，關閉選單或清理世界時才 SavePreferencesIfDirty，避免每次滑動都寫檔。

**設定位置**　檔案經 AssetPath 以執行檔位置解析，使用 formatVersion 1，依 camera、audio、display 分組；不存在時使用中性預設。

**關聯與限制**　儲存前也會解讀既有檔案，壞檔保留並回報，不以新值蓋過。保存失敗保持 dirty，後續清理或關閉時可重試。它只保存玩家偏好，不保存角色位置、關卡進度或敵人狀態。

**主要實作**　[Source/Core/Preferences/PlayerPreferences.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Preferences/PlayerPreferences.cpp#L168)

# 第十三章 音效

本章對應 F226 至 F235。原始碼固定於 `a158467b4fc2ca50f66253de83daeb976f22a2fc`，說明以靜態呼叫關係與現有設定為準，沒有聽取或執行遊戲驗證音效。

## 系統概觀與主要流程

啟動時 SoundDefinitionsLoader 讀取 sounds.json，ResourceManager 載入及快取 SoundData，SoundManager 把名稱、素材變體與設定註冊為可播放聲音。遊戲端透過 AudioSource 持有播放，或呼叫 PlayOneShot 交由管理器收尾。每次播放都由 XAudio2 SourceVoice 參照完整音訊資料，關閉時先銷毀 Voice 再釋放資料。

動作事件、無人機、敵人與場景決定何時播放，音效層處理素材選擇、播放速度及音量。玩家音量選項見第十二章，敵人放電與死亡見第五章，Lucian 事件編排見第十六章。本版本沒有世界座標音源、距離衰減或空間音效。

## 狀態解讀

停止、循環、一次性播放及 Ducking 有實際遊戲呼叫端。AudioSource 的暫停與恢復介面已實作，但目前未找到遊戲使用端。循環動作事件的管理分支已接入，不過現有動作事件尚未配置循環聲。以下保留這兩者的實際界線。

### F226 WAV 音效資料載入

**實作狀態**　遊戲已接入。

**用途與行為**　把檔案中的音訊樣本與格式讀成可交給 XAudio2 的 SoundData，並在格式不支援或檔案損毀時明確失敗。

**觸發與處理流程**　SoundData::Load 驗證 RIFF/WAVE 標頭與區塊邊界，讀取 fmt 和 data，處理奇數長度的填補位元組，再檢查聲道、採樣率、對齊及資料大小。ResourceManager 快取完成的音訊資料。

**設定與關聯**　素材路徑由 sounds.json 的 files 指定，資源層負責解析實際路徑；相同資料可供多個播放音源共用。

**界線與限制**　支援 PCM 8/16/24/32 bit 與 IEEE float 32 bit，包含相應 WAVEFORMATEXTENSIBLE。沒有 MP3、OGG 或壓縮 WAV 解碼，也沒有串流讀取。

**主要實作**　[SoundData.cpp 第 80 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundData.cpp#L80)。

### F227 命名音效定義與素材變體

**實作狀態**　遊戲已接入。

**用途與行為**　以穩定音效名稱把遊戲事件與實際素材分開，允許在資料檔調整分類、音量、循環及速度，不必修改呼叫端。

**觸發與處理流程**　Game 初始化時呼叫 SoundDefinitionsLoader::Load，逐一載入 Files 並 RegisterSound。讀取器驗證必要鍵及數值範圍；SoundManager 保存同名素材列表及 SoundSettings，拒絕重複名稱。

**設定與關聯**　assets/settings/sounds.json 使用 files、category、loop、volume、minSpeed、maxSpeed。左右腳步目前各配置兩個變體，播放時會隨機選擇。

**界線與限制**　所有素材會先完整載入，沒有執行中自動監看檔案。音效數值與字串有效也不代表一定能建立 XAudio2 Voice，註冊時仍會測試格式。

**主要實作**　[SoundDefinitionsLoader.cpp 第 7 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundDefinitionsLoader.cpp#L7)；[Game.cpp 第 124 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L124)。

### F228 一次性音效與隨機播放速度

**實作狀態**　遊戲已接入。

**用途與行為**　供揮劍、跳躍、命中、爆炸等短音效發出後自行播完，呼叫物件無須保存播放物件。

**觸發與處理流程**　PlayOneShot 先查音效名稱並拒絕循環定義，再建立 AudioSource 放入 m_OneShots。StartPlayback 隨機挑選素材變體，以 MinSpeed 至 MaxSpeed 的頻率比設定音高及速度，提交 XAudio2 buffer 並開始播放。

**設定與關聯**　各音效速度範圍與音量來自 sounds.json。腳步聲已使用 0.7 至 1.2 的速度變化，攻擊等多數目前維持倍率一。

**界線與限制**　每次都建立獨立播放資源，可以重疊。沒有同名同時發聲上限或防重播節流；無效名稱或循環設定回報失敗。

**主要實作**　[SoundManager.cpp 第 128 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L128)；[SoundManager.cpp 第 147 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L147)。

### F229 可持有與控制的 AudioSource

**實作狀態**　遊戲已接入。

**用途與行為**　讓 BGM、敵人移動聲、蓄力聲及勝利音效各自保存播放狀態，能停止或詢問自己那次播放。

**觸發與處理流程**　AudioSource::Play 向 SoundManager 取得來源 ID，再由 PlaySource 管理獨立 SourceSlot。重新播放會先停止舊 Voice，物件解構則 DestroySource。AudioSource 以 weak_ptr 借用管理器，管理器持有播放所需音訊資料。

**設定與關聯**　音效的分類與數值仍由註冊定義提供。來源 ID 與一次性播放共用同一底層 Voice 管理方式，但持有者決定何時停止。

**界線與限制**　同一 AudioSource 同時僅保存一個播放，重播會取代舊內容。這裡沒有世界位置、距離衰減、聲道平移或 3D 空間音效。

**主要實作**　[AudioSource.cpp 第 15 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/AudioSource.cpp#L15)。

### F230 循環音效播放

**實作狀態**　遊戲已接入。

**用途與行為**　讓背景音樂或其他明確定義為循環的聲音持續播放，直到來源停止、被取代或銷毀。

**觸發與處理流程**　StartPlayback 根據 IsLooping 把 XAUDIO2_BUFFER::LoopCount 設為 XAUDIO2_LOOP_INFINITE，整份資料提交一次後由 XAudio2 重複。Game 以 AudioSource 持有 Bgm，避免一次性管理器無法回收無限循環音。

**設定與關聯**　sounds.json 的 loop 為開關，目前 Bgm 設為 true。循環音走 PlaySource，PlayOneShot 明確拒絕循環定義。

**界線與限制**　循環範圍是整份音訊資料，沒有獨立前奏、循環起終樣本或跨段淡接設定。停止採 Voice 銷毀，不包含漸弱收尾。

**主要實作**　[SoundManager.cpp 第 169 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L169)；[TitleScene.cpp 第 13 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Scenes/TitleScene.cpp#L13)。

### F231 播放暫停、恢復與停止

**實作狀態**　停止已接入遊戲，暫停與恢復為共用能力。

**用途與行為**　底層提供保留播放位置的暫停與恢復，以及釋放當次播放的停止，讓來源持有者可以選擇不同生命週期操作。

**觸發與處理流程**　PauseSource 在有效且未結束的 Voice 上呼叫 Stop 並記錄 IsPaused；ResumeSource 呼叫 Start 繼續。StopSource 則 DestroyVoice、清除資料與名稱，之後重新 Play 會從頭建立。

**設定與關聯**　AudioSource 封裝這三種操作。停止已用於場景、敵人、蓄力及動作事件清理，暫停與恢復目前只有公開介面及實作。

**界線與限制**　盤點修正。未找到遊戲端呼叫 AudioSource::Pause/Resume，因此不能把遊戲暫停解讀為音訊也暫停。暫停選單目前主要以 Ducking 降低 BGM。

**主要實作**　[SoundManager.cpp 第 249 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L249)。

### F232 播放結束查詢與回收

**實作狀態**　遊戲已接入。

**用途與行為**　判斷音訊是否已播完，讓一次性聲音自動釋放，也讓勝利流程可以等音效結束再接受確認。

**觸發與處理流程**　IsSourceFinished 用 GetState 查 BuffersQueued，沒有 Voice 或來源時也視為結束。Game 每幀呼叫 SoundManager::Update，刪除已完成的 m_OneShots，AudioSource 解構再銷毀對應來源。

**設定與關聯**　持有來源可呼叫 IsFinished；IsPlaying 另外排除 IsPaused。StageFlowController 的勝利流程會同時等待角色、攝影機及勝利聲。

**界線與限制**　循環聲正常播放時不會自然結束，需主動停止。完成判斷由每幀查詢完成，沒有以 XAudio2 播放完成回呼驅動遊戲邏輯。

**主要實作**　[SoundManager.cpp 第 233 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L233)；[StageFlowController.cpp 第 96 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Stage/Flow/StageFlowController.cpp#L96)。

### F233 主音量與分類音量控制

**實作狀態**　遊戲已接入。

**用途與行為**　讓玩家分別調整整體、背景音樂與音效響度，同時保留作者對單一音效的音量設定。

**觸發與處理流程**　SetMasterVolume 更新 MasteringVoice；SetBgmVolume 與 SetSeVolume 記錄 0 至 1 倍率並重新套用所有來源。ApplyVolume 用音效本身 Volume 乘分類倍率，主音量再作用於最終混音。

**設定與關聯**　作者值在 sounds.json，玩家值在 player_preferences.json，Options 透過 Game::ApplyPlayerPreferences 交給 SoundManager。單一音效也有 SetVolume 共用介面。

**界線與限制**　作者 Volume 允許 XAudio2 範圍內大於一的增益，玩家分類選項限制 0 至 1。沒有動態範圍壓縮器、限幅器或環境混響。

**主要實作**　[SoundManager.cpp 第 347 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L347)；[Game.cpp 第 692 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L692)。

### F234 BGM Ducking

**實作狀態**　遊戲已接入。

**用途與行為**　在暫停選單或勝利演出期間壓低背景音樂，讓選單操作與演出音效更清楚，離開流程後可恢復。

**觸發與處理流程**　SetBgmDucking 保存 0 至 1 倍率並重套所有來源。ApplyVolume 僅對 BGM 把分類音量再乘 Ducking。Game 開啟暫停時設定選單倍率，恢復或清世界時設回一；StageFlowController 開始勝利時設定勝利倍率。

**設定與關聯**　暫停倍率位於 pause_menu.json，勝利倍率位於 victory.json。它與玩家 BGM 音量相乘，不改寫玩家原有選項。

**界線與限制**　目前直接更換倍率，沒有攻擊、保持與釋放的音量包絡。SE 類別不受影響，世界慢動作也沒有透過此功能自動調整音高。

**主要實作**　[SoundManager.cpp 第 320 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L320)；[StageFlowController.cpp 第 78 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Stage/Flow/StageFlowController.cpp#L78)。

### F235 動作與階段所屬音效的清理

**實作狀態**　動作事件分支已接入，目前資料未配置循環動作聲。

**用途與行為**　讓由動作事件開始的循環聲跟隨動作生命週期，避免招式中斷、切階段或角色結束後繼續無限發聲。

**觸發與處理流程**　EmitActionEvent 遇到 Sound 名稱時先詢問 IsLooping。循環聲建立可持有 AudioSource，並記錄是否屬於 Phase；StopEventSounds 在 Phase 切換只停止該階段來源，在 Action 結束及控制器解構時停止全部。

**設定與關聯**　lucian.json 的事件名稱採 Sound 加名稱，聲音是否循環由 sounds.json 定義；非循環聲交給 PlayOneShot 自行播完。

**界線與限制**　盤點修正。機制已接到正式動作事件，但目前 Sound 事件使用的動作聲沒有循環定義。它是已接入的通用分支，不能推導現有招式已有一種循環聲演出。

**主要實作**　[LucianAction_AnimationEvents.cpp 第 113 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp#L113)。

# 第十四章 輸入、視窗與執行環境

本章涵蓋 F236 至 F251。Windows 訊息及視窗生命週期由 Application 管理，InputManager 每幀讀硬體，InputActions 再轉成玩家、選單與攝影機的操作訊號。Game 決定目前輸入模式與更新順序，角色控制器才決定如何回應。

輸入處理與遊戲行為需要分開確認。資料表內仍有互動、道具、必殺及自爆等預留訊號，本章會明確標示。手把組合鍵仲裁已具備，不表示對應技能全部完成。Debug 的 ImGui 輸入占用也與 Release 遊戲操作區分。

以下依固定版本靜態閱讀，硬體連接、DPI、多螢幕及視窗切換效果沒有在本次工作中實機驗證。

### F236 GameInput 鍵盤輸入

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每幀 InputManager 用 Microsoft GameInput 取得最新鍵盤 reading，先保存前一幀狀態，再清空並填入目前按下的 Virtual Key。InputActions 統一把 WASD、Space、H、U 等轉成移動及動作訊號，角色與選單讀取操作名稱，無須各自直接查詢 Windows 鍵盤。

**設定、關聯與限制**　按鍵對應目前固定在 InputActions.cpp，共用按鍵表同時供操作提示使用，沒有玩家自訂按鍵檔。多個鍵盤按種類彙整讀取。限制是每幀查最新狀態，兩幀之間完整按下又放開的極短操作可能漏掉，尚無完整歷史事件佇列重播。

[主要實作 InputManager.cpp 第 161 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L161)

### F237 滑鼠按鍵、移動與滾輪差值

**實作狀態**　遊戲已接入，滾輪差值屬共用輸入能力。

**用途、觸發與流程**　ReadMouse 保存按鍵狀態，並以 GameInput 累積位置減去前次位置取得 DeltaX、DeltaY、WheelX 與 WheelY。第一次成功讀取或失去 reading 後不計差值，避免把累積量當成本幀移動。InputActions 使用按鍵進行攻擊及鏡頭拖曳，以位移差值控制視角。

**設定、關聯與限制**　實際操作包括左鍵輕攻擊、右鍵重攻擊、CameraLookDelta 與 MouseLookDelta；滑鼠被工具占用時對應動作會清空。盤點修正，滾輪已被讀取保存，但 InputActions 沒有把它映射成遊戲操作，不能因此宣稱已有滾輪縮放鏡頭功能。滑鼠位移是距離，視角端不再乘時間。

[主要實作 InputManager.cpp 第 176 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L176)

### F238 手把按鈕、類比搖桿與扳機

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　InputManager 為已連接控制器保存本幀及前幀標準 Gamepad 狀態，包含按鈕、左右搖桿與扳機。InputActions 選第一支標準手把，左搖桿移動、右搖桿鏡頭或子機瞄準，A/X/Y 對應跳躍與攻擊，LT 鎖定、RT 閃避，選單另用共用訊號處理。

**設定、關聯與限制**　裝置讀取失敗時清回中立，避免舊輸入卡住。一般遊戲不合算多支手把，也沒有每位玩家的裝置分配；專案仍是單玩家操作。組合鍵表還保留未完成必殺、道具及自爆輸入，按鍵有對應並不代表那些效果已實裝，見 F241。

[主要實作 InputManager.cpp 第 198 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L198)

### F239 按下、按住與放開狀態

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　SetButton 合併鍵盤、滑鼠及手把來源，分別產生 IsDown、IsPressed 與 IsReleased。按住可支援蓄力、抓子機與繼續跑步，剛按下用來起招及開關，放開則用於結束保持。查詢不消耗訊號，因此同一幀多個系統能取得一致的操作狀態。

**設定、關聯與限制**　邊緣來自本幀與前幀比較，並保存前次 Action 狀態，使裝置拔除仍能交付放開。焦點切換另用重設旗標避免誤判，詳見 F243。動作層再依接續規則安排優先權與緩衝；輸入層本身不決定本次攻擊會接第二段或旋轉派生。

[主要實作 InputActions.cpp 第 119 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L119)

### F240 搖桿死區與斜向輸入限制

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　InputActions 對每個搖桿軸套用絕對值小於 0.15 就歸零的死區，降低回中漂移。取 Move 時合併鍵盤與手把，若向量長度超過一就正規化，避免斜向及多來源疊加跑得更快；CameraLook 則將每軸限制在負一到一。

**設定、關聯與限制**　死區與扳機按下門檻目前是程式內常數，扳機門檻為 0.5。此為逐軸切除，沒有圓形死區或死區後重新映射全量程。小於一的移動量會保留，供角色調整移動；實際速度與步態還要看第一章的行動規則。鎖定目標切換另使用自己的門檻邊緣判斷。

[主要實作 InputActions.cpp 第 107 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L107)

### F241 手把組合鍵與主按鍵占用

**實作狀態**　輸入仲裁已接入，組合技效果仍預留。

**用途、觸發與流程**　右肩鍵作修飾鍵時，InputActions 只在主鍵新按下或組合已持續的情況啟動組合。用過的 X、Y 或右搖桿按下會加入 consumed 集合，直到主鍵放開才解除，避免放開修飾鍵後同一個按住動作突然變成普通攻擊或鏡頭復位。

**設定、關聯與限制**　目前表內組合是 Special1、PodProgram 與 SelfDestruct。盤點修正，這些組合的輸入辨識與抑制普通操作已具備，對應必殺與自爆效果仍未完成；一般互動及道具也有預留按鍵。此能力應計為輸入規則，不能當作三個已完成戰鬥技能。

[主要實作 InputActions.cpp 第 236 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L236)

### F242 輸入裝置連接與拔除

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　初始化登錄 GameInput 裝置通知，非同步 DeviceChanged 只將連接或斷開事件放進受鎖保護的佇列。下一次主執行緒 Update 再取出通知，新增裝置或移除原裝置，使輸入輪詢中的控制器容器不會被背景回呼直接改動。

**設定、關聯與限制**　裝置清單以 GameInput 裝置識別比對，結束時先取消通知再釋放資料。即使遊戲輸入目前停用，連接變更仍會處理，返回遊戲時清單可保持正確。這裡沒有玩家裝置選單、重映射或多人配對流程，實際操作依 F238 選第一支標準手把。

[主要實作 InputManager.cpp 第 64 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L64)

### F243 失焦清除與恢復防誤觸

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Application 收到 WM_ACTIVATEAPP 時通知 InputManager 是否啟用。狀態切換會清除鍵盤、滑鼠與手把快取；恢復後第一次讀取把前幀設為等於目前狀態，因此原本一直按住的按鍵保留 Down，卻不被當成新的 Pressed。滑鼠差值也歸零，避免突然轉頭。

**設定、關聯與限制**　關閉確認對話同樣停用輸入，結束後按前景狀態恢復。主迴圈同時重設時計，防止系統停頓累積成過大的下一幀時間。這是輸入連續性處理，沒有表示失焦時世界一定自動開啟暫停選單；更新是否繼續由視窗最小化與 Game 流程決定。

[主要實作 InputManager.cpp 第 106 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L106)

### F244 選單與遊戲操作的輸入隔離

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Game 在暫停選單處理前依目前畫面選擇 InputMode。InputActions 讓 Player 與 Menu 的動作查詢互斥，Game 又將開啟、關閉或返回標題的那一幀視為暫停幀，跳過世界更新，避免 A 確認同時起跳、Y 重設同時重攻擊或 Esc 關閉時又觸發另一層。

**設定、關聯與限制**　隔離主要依輸入分類及單幀更新順序完成，沒有替每個按鍵建立永久消耗紀錄。暫停命令、攝影機與開發快捷鍵另由使用端控制。選單處於 Photo Mode 時仍可用自由鏡頭，但角色動作不跟著更新；設定與 UI 行為見第十二章。

[主要實作 Game.cpp 第 703 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L703)

### F245 ImGui 輸入占用處理

**實作狀態**　僅 Debug 已接入。

**用途、觸發與流程**　Debug 的 Game 先從 DebugManager 取得鍵盤與滑鼠是否被工具占用，再交給 InputActions。被占用的鍵盤不產生角色與選單訊號，滑鼠按鍵及位移也可分別屏蔽；F2 與 F3 特意保留，方便編輯輸入框取得焦點時仍能開關工具。

**設定、關聯與限制**　Release 不建立這組 ImGui 攔截流程。只開啟 F3 並不等於自動停用所有手把或暫停世界，攔截依鍵盤、滑鼠的實際 capture 狀態。編輯模式的場景點選及放置另檢查 UI 視窗與右鍵狀態。這個機制與 F244 遊戲選單的 InputMode 相互配合。另有原索引未獨列的 Debug F8 玩家死亡測試，訊號由本層產生，Game 在遊戲流程允許時施加致命傷。

[主要實作 Game.cpp 第 214 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L214)
[F8 玩家死亡測試使用端](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L349)


### F246 游標隱藏與範圍限制

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　主迴圈依 Game.IsMouseLookActive、輸入啟用及關閉對話狀態，呼叫 UpdateMouseCapture。啟用時把客戶區轉成螢幕座標並 ClipCursor，將游標隱藏；停止操作、失焦或最小化時解除限制並恢復箭頭，WM_SETCURSOR 也維持客戶區內的隱藏狀態。

**設定、關聯與限制**　第三人稱視角、Photo Mode 右鍵拖曳與編輯鏡頭由各使用端決定何時需要限制。此處把游標限制在視窗範圍，沒有持續將它重設到中心；滑鼠相對移動由 GameInput 差值提供。取得客戶區或座標轉換失敗時保留安全返回，不能宣稱永遠成功擷取。

[主要實作 Application.cpp 第 364 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L364)

### F247 視窗與無邊框模式切換

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　F11 的 WM_KEYDOWN 在排除按鍵重複後呼叫 ToggleFullscreen。進入前保存原本視窗矩形，切換成 Popup 樣式並設為固定 1920×1080，返回時恢復原位置與尺寸。WM_SIZE 隨後通知 Game 重建畫面目標，切換完成後重設主迴圈時計。

**設定、關聯與限制**　一般視窗客戶區為 1280×720，尺寸目前寫在 Application 常數。盤點修正，這是無邊框模式且直接設在桌面座標零零，未看到依目前螢幕查詢 monitor 範圍的實作。沒有獨占全螢幕、任意解析度清單或內部渲染比例，不能把名稱 Fullscreen 解讀成 DXGI 獨占模式。

[主要實作 Application.cpp 第 169 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L169)

### F248 固定畫面比例與 DPI 變更

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　建立視窗時使用 Per Monitor Aware V2，必要時退回舊 DPI-aware 呼叫，以指定客戶區像素調整外框大小。收到 WM_DPICHANGED 後使用建議位置，重新算一般視窗外框並套用固定尺寸；系統選單的縮放與最大化命令會被擋下，維持既定十六比九畫面。

**設定、關聯與限制**　目前兩組固定像素尺寸由 Application 管理，WM_SIZE 再同步 Renderer、文字目標及後處理資源。這裡處理 Windows 視窗與渲染目標，不提供 UI 文字自動排版或任意比例 letterbox。移到不同 DPI 螢幕後的實際視覺結果仍需要遊戲內人工驗證。

[主要實作 Application.cpp 第 199 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L199)

### F249 遊戲視窗停用 IME

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Application 建立視窗後用 ImmAssociateContextEx 解除輸入法關聯，語言變更時再次解除，並攔截 IME 組字與輸入訊息。專案目前沒有玩家文字輸入欄，因此這能避免玩遊戲時意外出現組字視窗或輸入法狀態影響操作，Debug 的 ImGui 也有對應輸入法設定。

**設定、關聯與限制**　這個行為針對本遊戲視窗，沒有全系統關閉使用者的輸入法。若未來加入聊天、命名或文字欄位，就需要重新安排組字與焦點流程。文字渲染能顯示中文與日文，和是否允許 IME 輸入是不同能力；本項不能被理解成已具備多語文字輸入。

[主要實作 Application.cpp 第 48 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L48)

### F250 關閉視窗與 Alt+F4 確認

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　WM_CLOSE 先釋放滑鼠限制、停用輸入並標記正在確認，顯示預設選否的 Yes/No 對話。選是才送出結束訊息；取消則依目前前景狀態恢復輸入並重設時計，回到遊戲。旗標防止對話期間的重複關閉訊息再疊一個確認框。

**設定、關聯與限制**　這條流程同時涵蓋視窗關閉按鈕、Alt+F4 及遊戲提出的 ExitRequest。它是程式離開確認，沒有進度存檔或未保存關卡草稿的合併保證；編輯器的未儲存提示有獨立流程。只有確認後主迴圈才進入明確的 Shutdown 與資源釋放順序。

[主要實作 Application.cpp 第 314 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L314)

### F251 優先選擇高效能硬體 GPU

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Renderer 初始化時嘗試 IDXGIFactory6，依 High Performance 偏好列舉 Adapter；舊環境則依一般列舉順序。跳過軟體裝置，逐個嘗試建立 Feature Level 11.0 的 D3D11 裝置，第一個成功者即為實際 GPU，並保存名稱供 Performance 視窗顯示。

**設定、關聯與限制**　Application 另外匯出 NVIDIA 與 AMD 的高效能偏好提示。這是裝置建立策略，沒有執行中換 GPU 或使用者選卡介面；系統與驅動仍可能影響列舉結果。所有硬體都不支援或建立失敗時回報錯誤，這條一般初始化流程沒有自動退回 WARP 的分支。

[主要實作 Renderer.cpp 第 43 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Device/Renderer.cpp#L43)

# 第 15 章　模型、資源與共用繪製能力

本章涵蓋 F252 至 F264。資源通常經 `AssetPath` 解析路徑，由 `ResourceManager` 查快取，再交給匯入器、Texture 或 Shader 建立資料。載入完成的模型、貼圖、Shader 與 Clip 以唯讀共享參照交給物件，Transform、外觀及動畫播放狀態仍由各物件持有。

這一章同時收錄遊戲已使用的底層能力與尚未找到實際使用端的共用 API。尤其 F260 的 INI 讀取、F263 的部分文字與局部格式，不能直接解讀成已完成一套遊戲設定或對話系統。F264 是原清單的合併索引，涵蓋球形敵彈的批次描畫與材質算法，傷害、彈幕及壽命管理另見第 05、10 章。

本快照另包含 DDS 檔案／記憶體貼圖載入及 Checkerboard 程序貼圖，分別放在 F254、F261 一併說明，避免漏掉原清單未展開的資源能力。只確認原始碼與呼叫關係，沒有宣稱所有素材或硬體路徑都已實機測試。

### F252 Assimp 靜態模型匯入

**實作狀態** 遊戲已接入。

**用途與流程** `ResourceManager::LoadModel()` 解析模型路徑後呼叫 `AssimpModelLoader::Load()`，要求左手座標、三角化、補平滑法線及切線，並開啟節點 Transform 烘焙。匯入器逐一複製 Mesh、索引及材質資料，確認頂點索引合法，再由 StaticModel 建立 GPU Mesh、材質常數與局部 Bounds，供建築及裝備等物件共用。

**設定與界線** 模型路徑由物件種類或素材契約指定。非三角面、沒有位置或無有效索引的 Mesh 會按對應規則略過或失敗，警告可回報。此路徑把節點姿勢烘到頂點，不保留可播放的節點動畫，骨骼動畫改走 F253。

**主要實作** [靜態模型載入與轉換](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AssimpModelLoader.cpp#L17)

### F253 骨骼模型、骨架與動畫匯入

**實作狀態** 遊戲已接入。

**用途與流程** `AnimationLoader::LoadModel()` 建立節點父子關係、骨骼 Offset、頂點權重與材質，SkinnedModel 再建立 GPU 幾何並保留原始 Mesh。`LoadClip()` 選取指定 Animation Stack，將 Position、Rotation、Scale Key 依名稱對應到模型 Skeleton 的節點。ResourceManager 以模型、動畫檔與 Stack 組合快取，避免錯用不同骨架的通道索引。

**設定與界線** 各角色動畫資料檔指定素材，蒙皮骨骼容量由共用常數定義。無對應節點的動畫通道會略過，完全無可用通道則失敗。盤點修正　名稱對應並未提供任意骨架的自動 Retarget，換角色仍需核對階層、軸向、Bind Pose 與權重。

**主要實作** [骨骼模型載入](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AnimationLoader.cpp#L130) 與 [Clip 通道對應](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AnimationLoader.cpp#L262)

### F254 材質、外部與內嵌貼圖

**實作狀態** 遊戲已接入，共用載入器支援多種來源。

**用途與流程** `AssimpConverter` 複製材質色、Emission 等資料，將 Diffuse 第一槽轉成 TextureSource。外部圖片保留子目錄，失效的作者絕對路徑可退回同包同名圖片；內嵌來源會複製壓縮圖片 bytes，或將 BGRA Texel 轉 RGBA，避免依賴已銷毀的 Importer。Texture 支援檔案、記憶體圖片及原始像素，另可走 DDS 載入。

**設定與界線** 圖片失敗時，模型可保留材質色並回報警告；幾何或骨架錯誤仍會失敗。讀取到 Specular 等值不表示 Toon Shader 會完整使用所有材質屬性，目前貼圖轉換主要處理 Diffuse 首槽，沒有完整 PBR 通道匯入。

**主要實作** [內嵌及外部貼圖轉換](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AssimpConverter.cpp#L111)

### F255 色彩貼圖與原始數值取樣

**實作狀態** 遊戲已接入。

**用途與流程** Texture 建立時接受 `TextureSamplingMode`，色彩貼圖使用 sRGB 格式，讓 GPU 取樣時轉成 Linear；Face SDF 等數值資料使用 Raw UNORM，保留通道數值。ResourceManager 的貼圖快取 Key 包含模式，同一檔案以兩種用途載入時不會誤共用錯誤格式。DDS 路徑也依模式選擇對應載入旗標。

**設定與界線** 模式由呼叫端傳入，預設是 ColorSRGB。它不會自動判斷檔名或圖片內容，也不負責校正來源圖片本身的製作色域。使用 SDF、Mask 或其他資料圖時，應明確確認 Raw 參數；否則數值轉換會改變門檻判斷。

**主要實作** [快取依取樣模式區分](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Resource/ResourceManager.cpp#L25) 與 [GPU 格式選擇](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/Texture.cpp#L29)

### F256 資源快取與共享

**實作狀態** 遊戲已接入。

**用途與流程** ResourceManager 為貼圖、Shader、靜態模型、骨骼模型、Clip 及音效資料各維護快取。每次要求先解析正規化路徑並查 Key，存在就回傳同一資源，缺少才建立；載入失敗不新增成功項目。Shader Key 包含 Shader 路徑、蒙皮型別及 Geometry Shader，Clip Key 包含模型與 Stack。

**設定與界線** 模型、圖片、Shader 與 Clip 對外提供唯讀 shared_ptr，角色各自保存播放與外觀狀態。快取由明確 Shutdown 清空，仍被使用端持有的共享資源不會立刻失效。沒有看到基於記憶體壓力或距離的自動淘汰，也不會因為磁碟檔案改動就自動熱更新。

**主要實作** [資源快取與型別介面](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Resource/ResourceManager.h#L23)

### F257 非同步預載、完成與取消

**實作狀態** 遊戲已接入。

**用途與流程** `BeginPreload()` 建立 DX11 Deferred Context，以 `std::async` 啟動單一背景工作。`Texture::ScopedUploadContext` 讓該執行緒的圖片上傳與 Mip 生成記錄到 Deferred Context，工作結束產生 Command List。主執行緒 `FinishPreload()` 取得結果，透過 Immediate Context 執行該清單，才讓場景完成初始化。

**設定與界線** 同時只接受一個預載，取消以 atomic flag 通知，隨後仍收回 future 並處理已排入的上傳。盤點修正　背景工作可做 CPU 匯入及必要資源建立，並非整套 Game 或所有 GPU 呼叫平行執行；使用者操作期間仍由主執行緒安排世界建立與繪製。

**主要實作** [背景工作與 Deferred Context](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Resource/ResourceManager.cpp#L274)

### F258 素材根目錄與路徑解析

**實作狀態** 遊戲已接入。

**用途與流程** `AssetPath::Resolve()` 接受 UTF-8 路徑，將相對路徑接到執行檔目錄。若第一段是 assets，會檢查 `SSS_ASSET_ROOT`，有設定時改接指定素材根目錄；沒有設定就使用 exe 旁的 assets。最後轉成正規化的絕對 UTF-8 路徑，讓執行時工作目錄改變也不影響素材定位。

**設定與界線** `SSS_ASSET_ROOT` 必須是絕對路徑，空路徑、環境變數過長與檔案系統例外會回傳錯誤。Shader 及 config 仍依執行檔位置處理。盤點修正　部分舊架構文字提到 ResourceManager::ResolvePath，本快照實際共用解析入口已是 AssetPath。

**主要實作** [路徑與素材根目錄規則](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/AssetPath.cpp#L18)

### F259 JSON 格式、鍵名與數值驗證

**實作狀態** 遊戲已接入，共用能力由各 Loader 採用。

**用途與流程** `JsonData` 提供格式版本、物件型別、必要鍵、未知鍵、整數／布林／字串／向量及有限數值的檢查。`Fail()` 將檔案與鍵路徑加入錯誤，讓 Loader 能指出哪一項不合法。各資料 Loader 再加上自己特有的條件，例如起訖順序、範圍或跨資料的一致性，驗證通過後才交給使用端。

**設定與界線** 驗證規則由 C++ Loader 定義，JSON 的 formatVersion 決定可接受格式。它沒有獨立 JSON Schema 自動推導系統，也不能保證所有 Loader 對未知鍵的策略完全相同。錯誤發生後如何保留舊值、停止建物件或以中性值繼續，仍由各功能擁有者決定。

**主要實作** [共用 JSON 鍵與型別檢查](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/JsonData.cpp#L101)

### F260 JSON 安全寫入與 INI 唯讀工具

**實作狀態** JSON 遊戲及工具已使用，INI 僅確認共用能力。

**用途與流程** `JsonFile::Save()` 先把文件完整序列化，再寫入帶 Process ID 的暫存檔；關閉成功後，以 Windows Replace 及 Write Through 旗標取代原檔。失敗時清理暫存檔並拋出例外。另一組 `IniFile` 提供字串、整數、浮點與布林唯讀查詢，缺值或解析失敗可回傳指定預設值。

**設定與界線** JSON 被偏好與作者工具保存流程使用，保留鍵順序的版本可支援易讀輸出。盤點修正　全域搜尋未找到 IniFile 在工具自身以外的呼叫，因此不能把它算成現有遊戲調參方式；本專案調整值仍以 JSON 為準。本索引保留兩組工具的原始合併映射。

**主要實作** [JSON 暫存與取代](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/JsonFile.cpp#L26) 與 [INI 讀取工具](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/IniFile.cpp#L47)

### F261 程序幾何與測試貼圖生成

**實作狀態** 遊戲已接入。

**用途與流程** PlaneMesh、BoxMesh、CylinderMesh、RampMesh 產生地面、平台、圓柱與斜坡頂點及索引，地形物件建立對應模型並同步碰撞形狀。SphereMesh 用於無人機子彈幾何，避免每次射擊重新建立 GPU 資源。Texture 也能產生純色、白色及 Checkerboard 圖片，地形使用格紋方便觀察尺寸與方向。

**設定與界線** 地形尺寸來自關卡物件 properties，生成器負責幾何，移動與碰撞仍走第 10 章。這些是固定形狀生成器，沒有布林建模、任意地形雕刻或動態拓撲編輯。變更尺寸時需透過地形 Setter 同步模型及 Collider，不能只改其中一邊。

**主要實作** [平台建立與幾何使用](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Terrain/StagePlatform.cpp#L11) 與 [Checkerboard 生成](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/Texture.cpp#L303)

### F262 Sprite、Billboard 與 Sprite Sheet 動畫

**實作狀態** 遊戲已接入。

**用途與流程** SpriteBase 提供四邊形貼圖與 UV 範圍，Animation2D 再將範圍按欄列分成動畫格，依 FPS 推進循環或非循環播放，非循環結束保留末格。LoadingScreen 使用這個動畫入口。SpriteBillboard 依攝影機建立朝向，遇到鏡頭重合或近垂直視角時保留穩定基準，粒子系統使用其描畫能力。

**設定與界線** 素材、格數與速度由具體使用端提供，Loading 來自 scene_flow 資料；粒子的 Atlas 另由自己的更新規則管理。這些元件提供平面圖像能力，沒有骨架式 2D 動畫編輯器。主動呼叫 Stop 會回到首格，自然播放結束則保留末格；實際顯示由 Sprite Draw 取 UV。

**主要實作** [Sprite Sheet 時間與格號](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Sprite/Animation2D.cpp#L6) 與 [Billboard 朝向](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Sprite/SpriteBillboard.cpp#L7)

### F263 遊戲內字型、文字與局部顯示

**實作狀態** 基本文字已接入，部分顯示與局部樣式僅確認共用 API。

**用途與流程** TextRenderer 以 DirectWrite 排版、Direct2D 描畫，同包載入 Noto Sans JP 與 MelodyLine。UI 可提交 UTF-8 或寬字串，選字型、粗細、大小、對齊與陰影，文字要求最後統一畫到 Back Buffer。`DrawStringPartial()` 還可按 UTF-16 顯示數裁切文字，避免截斷 Surrogate Pair，並接受局部字型與顏色覆寫。

**設定與界線** HUD、Loading 及選單已有基本、框內及 UTF-8 文字使用端。盤點修正　未找到 DrawStringPartial 的實際 UI 呼叫，不能宣稱已有打字機對話；顯示計時也留給未來呼叫端。局部樣式與文字描畫能力不等同已完成 NPC 對話系統。

**主要實作** [文字 API 與局部格式契約](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Text/TextRenderer.h#L42) 與 [部分文字實作](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Text/TextRenderer.cpp#L358)

### F264 球形敵彈批次繪製與材質樣式

**實作狀態** 遊戲已接入，本索引合併多項圖像能力。

**用途與流程** BulletRenderer 把位置、半徑、樣式編號、強度與動畫時間寫入 Structured Buffer，以 Instancing 一次提交多顆相同混合模式子彈。VS 生成面向鏡頭的四邊形，PS 裁成圓，重建半球法線，再合成 Fresnel 輪廓、流動分形雜訊、假光源明暗及高光，形成球形發光外觀並參與 HDR Bloom。

**設定與界線** `bullet_styles.json` 控制顏色、透明、雜訊及高光，支援不透明、加算與 Alpha；Alpha 在 Manager 排序後提交。它的假光照不讀場景方向光，圓形仍是平面 Impostor。此入口供敵方 BulletManager 使用，無人機子彈另走模型路徑，不能混為同一渲染器。

**主要實作** [Instancing 提交](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Projectile/BulletRenderer.cpp#L164) 與 [球形材質 Shader](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/BulletOrbPS.hlsl#L49)

# 第十六章 關卡與參數編輯工具

本章涵蓋 F265至F296，全部屬於 Debug 工具。Release 會使用保存好的關卡與設定資料，但不建立這些 ImGui 面板、編輯器或預覽入口。

編輯流程分為選取或修改配置、共同驗證、在 Game 的安全更新位置套用，以及明確保存。關卡稿與共用角色／渲染設定各自持有修改狀態；遊玩造成的角色位移、敵人死亡不會反向污染作者配置。F1 決定編輯控制模式，F3 只管理工具視窗，兩者不可混為同一個開關。

本章與第一、二章的動作規則、第七章的動畫與二次運動、第八章的渲染及第十一章的關卡配置共用資料結構。以下會特別標明即時套用、Apply 後套用與需重新建立角色的差別。

### F265 F1 關卡編輯模式

**實作狀態**　Debug 工具已接入

**用途與流程**　Game::Update 在一般遊戲控制模式收到 ToggleEditorMode 時，先要求 CameraManager 切換編輯相機，成功後才同步 SceneEditor 的啟用狀態；進入後將玩家輸入改成 CameraOnly。

**設定位置**　F1 是 InputActions 內的開發操作，模式不保存到關卡或玩家偏好檔。

**關聯與限制**　讀取中、暫停選單、Photo Mode 及勝利／Game Over 流程不在一般控制分支，無法用同一路徑切入。場景清除或流程停止會退出編輯模式。此功能在 Release 的接入點被 _DEBUG 排除。

**主要實作**　[Source/Core/Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L317)

### F266 編輯模式暫停與模擬

**實作狀態**　Debug 工具已接入

**用途與流程**　SceneEditor::SetEnabled 每次切換時重設模擬狀態。啟用編輯器後預設停止物件、子彈、碰撞及粒子推進；Placement Tools 的 Simulate world 開關允許恢復世界更新，攝影機與修改套用則持續可用。

**設定位置**　模擬值只保存在編輯器執行狀態，不寫入 stage JSON；UI 入口為 ScenePlacementTool::DrawControls。

**關聯與限制**　模擬中仍停用正常玩家操作。Scene 邏輯仍由 Game 呼叫，但關卡勝敗控制會檢查編輯模式，以免停止時誤觸發流程。F3 顯示與否不決定模擬狀態。

**主要實作**　[Source/Core/Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L366)

### F267 編輯攝影機與視點還原

**實作狀態**　Debug 工具已接入

**用途與流程**　CameraManager::SetEditorCameraEnabled 保存原本 Camera 與控制器，建立 FreeCameraController 並從當前視點初始化；退出時取回原控制器及視點。Runtime Camera 面板可調位置、角度、移動速度及輸入感度。

**設定位置**　編輯鏡頭的即時值不隨 stage Save 保存；關卡鏡頭 Profile 與本工具分開編輯。

**關聯與限制**　與 Photo Mode 共用自由操作元件，但使用不同控制器狀態。退出時保留必要的裁切設定，還原視點不會把編輯相機的位置當作玩家出生點。場景切換仍會清除舊相機借用。

**主要實作**　[Source/Camera/CameraManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraManager.cpp#L149)

### F268 場景與共用設定搜尋列表

**實作狀態**　Debug 工具已接入

**用途與流程**　Scene Contents 依 Objects、Areas、Camera profiles、Lighting profiles 及 Shared settings 顯示可選項目。Item 輔助函式用名稱與 keywords 配合文字篩選，選取後只保存種類與配置 ID，再交給 Inspector 查找資料。

**設定位置**　列表來自 SceneDefinition 與共用設定頁的固定入口，未儲存項目會附修改標示。

**關聯與限制**　選取不長期保存可能失效的物件指標。搜尋同時可命中頁面內容的關鍵字；它用於篩選作者配置與工具頁，並非對全專案原始碼或素材建立全文索引。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp#L307)

### F269 場景射線點選

**實作狀態**　Debug 工具已接入

**用途與流程**　SELECT 模式把滑鼠像素透過 ViewProjection 的反矩陣轉成近遠平面射線，逐一檢查有效配置物件的 Collider，選出 hitT 最小者並同步 Inspector。沒有命中則保留原選取。

**設定位置**　操作為 F1 模式中的左鍵，幾何交會在 ScenePlacementTool 的 IntersectCollider 輔助函式處理。

**關聯與限制**　略過停用物件、停用 Collider、Attack 與 Hurt 判定。ImGui 占用滑鼠、彈出選單或按住右鍵旋轉時不進行點選；以碰撞體挑選，未提供模型三角形精確拾取。

**主要實作**　[Source/Tools/Editor/Scene/ScenePlacementTool.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ScenePlacementTool.cpp#L247)

### F270 新增地形敵人 Goal 與建築

**實作狀態**　Debug 工具已接入

**用途與流程**　Scene Contents 選擇 New type 後呼叫 SceneEditor::AddObject，建立 Ground、Platform、Ramp、Cylinder、近戰／遠程 Robot、Goal 或 Building。新 ID 由 MakeObjectId 避免重複，建立候選配置後經正式驗證。

**設定位置**　新物件使用對應 Definition 預設值；Building 可選模型編號並以預設縮放建立。

**關聯與限制**　關卡維持一位玩家，因此不能新增第二個 Lucian。有選取物件時新物件預設放在其旁邊，加入配置不代表立即寫檔；實際世界的建立由下一次安全更新位置處理。

**主要實作**　[Source/Tools/Editor/Scene/SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/SceneEditor.cpp#L302)

### F271 複製與刪除物件

**實作狀態**　Debug 工具已接入

**用途與流程**　DuplicateObject 複製選取物件的配置、分配新 ID 並沿 X 偏移後提交；RemoveObject 從配置刪除並將選取移回 Stage。兩者都經 SetDefinition 的編碼與載入驗證，再標記待套用。

**設定位置**　操作入口為 Inspector 的 Duplicate／Delete，結果由關卡 Save 保存。

**關聯與限制**　玩家 ID 在底層也受保護，無法複製或刪除。雖然舊錯誤訊息提到 terrain／enemy，實際 guard 只排除玩家，Goal 等可複製物件也走相同流程。刪除配置不會直接在走訪中銷毀世界物件。

**主要實作**　[Source/Tools/Editor/Scene/SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/SceneEditor.cpp#L357)

### F272 滑鼠連續放置

**實作狀態**　Debug 工具已接入

**用途與流程**　選擇 Place with mouse 或 Place copies of selected 後保存物件模板，滑鼠射線與指定水平基準面相交產生預覽。每次左鍵呼叫 PlaceObject，配置取得新的 ID；完成一個後仍留在 PLACE，可連續配置。

**設定位置**　基準高度、格線與吸附設定由 Placement Tools 的執行中狀態提供。

**關聯與限制**　玩家不可作為放置模板。複製放置保留模板其他配置，落點依基準平面計算，未實作自動貼合游標下的任意地表。按 Select objects / cancel placement 會退出放置。

**主要實作**　[Source/Tools/Editor/Scene/ScenePlacementTool.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ScenePlacementTool.cpp#L282)

### F273 滑鼠移動選取物件

**實作狀態**　Debug 工具已接入

**用途與流程**　Move selected with mouse 保存選取 ID 並切成 MOVE。UpdateAndDraw 每幀重新取得該配置，讓預覽跟隨射線與基準面的交點，左鍵提交 UpdateObject 成功後回到 SELECT。

**設定位置**　Use selected height 可把基準高度帶到目前物件；位置最終寫入該物件 InitialTransform。

**關聯與限制**　預覽未確認前不直接拖動世界物件。物件在編輯期間消失會 Reset 操作；UI 占用或右鍵旋轉時暫停拾取。它是平面落點式移動，沒有 XYZ 軸向拖曳手柄或自由三維 Gizmo。

**主要實作**　[Source/Tools/Editor/Scene/ScenePlacementTool.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ScenePlacementTool.cpp#L282)

### F274 放置預覽基準面與格點吸附

**實作狀態**　Debug 工具已接入

**用途與流程**　Placement Tools 管理 Base Y、Grid spacing、Show placement grid 與 Snap XZ。SnapPosition 以格距四捨五入 X／Z，預覽用對應 Collider 線框與十字標示，再依物件底部偏移調整高度。

**設定位置**　這些是編輯器操作參數；Snap selected XZ 另外可直接將目前配置原點對齊格點。

**關聯與限制**　格線以攝影機注視點附近為中心繪製有限範圍。吸附作用於物件原點，沒有頂點、邊、法線或物件表面吸附。角色預覽使用簡化標記，不能據此當成完整模型包圍體。

**主要實作**　[Source/Tools/Editor/Scene/ScenePlacementTool.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ScenePlacementTool.cpp#L131)

### F275 Inspector 的位置旋轉縮放

**實作狀態**　Debug 工具已接入

**用途與流程**　ImGui_Transform::Draw 先讀取 Transform，角度轉為度顯示，驗證有限值後再轉回弧度提交。Scene Inspector 用它修改 InitialTransform，再經 UpdateObject 同步配置及現有物件。

**設定位置**　位置與縮放隨 stage JSON 保存，角色位置代表出生配置，修改時也會移動目前角色。

**關聯與限制**　盤點修正　場景 Inspector 傳入 isYawOnly=true，因此現有物件面板只編輯 Yaw，沒有任意 XYZ 旋轉。Cylinder 的 X／Z 縮放聯動。較通用的三軸能力存在於元件函式，但此處接入受型別約束。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_Transform.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_Transform.cpp#L11)

### F276 尺寸啟用狀態與 Tint 編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　DrawObject 依型別提供平面寬深、盒體尺寸、圓柱半徑高度及斜坡上下長度等欄位；Active 與 Tint 也存進 SceneObjectDefinition。Reset appearance 只清除外觀覆寫，保留配置及尺寸。

**設定位置**　這些物件層設定由 stage Save 保存，預設外觀來自 SceneDefinitionApplier 的初始化快照。

**關聯與限制**　玩家不能停用；角色與建築模型的幾何尺寸不是此處直接重建的通用網格。Tint 與同類型共用 Outline 的設定範圍不同，這裡不會建立每個物件的獨立描邊設定。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp#L743)

### F277 攝影機互動參數編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Inspector 可改 Camera collision、Fade when occluding player，以及近遠淡出開關與距離覆寫。DrawCameraDistanceFade 先帶入共用 AlphaDither 值作參照，再將物件差異交給 UpdateObject。

**設定位置**　每物件 CameraInteraction 隨 stage JSON 保存；共用淡出參考值由 rendering.json 提供。

**關聯與限制**　Goal 感測器不參與相機阻擋與遮擋查詢；攝影機也忽略自身跟隨對象。畫面會停用不適用型別的控制。設定是否阻擋與是否淡化是兩條獨立用途，具體運作見第六章。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp#L783)

### F278 Area 的新增複製與刪除

**實作狀態**　Debug 工具已接入

**用途與流程**　AddArea 建立唯一 area ID 與初始 AABB；DuplicateArea 保留範圍及 Profile／移動設定、分配新 ID；RemoveArea 刪除該項後返回 Stage 選取。修改都標記為 stage settings 需要重新套用。

**設定位置**　Area 列表及 Inspector 按鈕操作 SceneDefinition.StageAreas，結果隨關卡檔案保存。

**關聯與限制**　Area 複製不自動位移，因此新舊範圍起初可能重疊，會依優先順位及定義順序選擇。刪除 Area 不會刪除其引用的攝影機或光照 Profile，也不會刪除區域內的世界物件。

**主要實作**　[Source/Tools/Editor/Scene/SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/SceneEditor.cpp#L395)

### F279 Area 範圍移動模式與優先順位

**實作狀態**　Debug 工具已接入

**用途與流程**　DrawArea 編輯 AABB、Priority 及 Profile 引用；DrawMovement 提供 Free3D、SideAxis、TopDown2D、Rail，並依模式顯示移動軸、軌道點、軌道軸及回軌速度，另可調切區後的方向保持。

**設定位置**　Area 與 Stage default movement 設定存在 stage JSON；UpdateArea 經共同 Loader 驗證後才接受。

**關聯與限制**　零長方向或無效範圍會被驗證拒絕，不能只靠 UI 滑桿視為合法。運行時同時命中多區域的選取規則仍由 StageAreaController 管理；編輯器不增加另一套規則。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp#L904)

### F280 攝影機 Profile 編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　選取 Camera profiles 後以 ImGui_AreaSettings::DrawCamera 編輯 Orbit／FixedAngle、Orbit／LookAhead／None 輸入模式、FOV、角度、平滑速度、Camera Arm、避障與前視參數。修改驗證後會重新套用關卡設定。

**設定位置**　Profile 保存於 stage JSON 的 camera.profiles，Area 只保存引用的 ID。

**關聯與限制**　Runtime Camera 的 Edit this camera profile 可直接跳到目前作用中的配置。現有介面主要編輯既有 Profile，沒有任意建立攝影機控制器類別的能力；玩家感度倍率仍是另一份本機偏好。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_AreaSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_AreaSettings.cpp#L70)

### F281 光照與 Toon Profile 編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　DrawLighting 提供 Ambient、Diffuse、方向光與 Body／Face Toon。光方向可用方位仰角或 XYZ 修改，角度輸入換算成同一向量，讓不同編輯方式保持一致。

**設定位置**　Profile 位於 stage JSON 的 lighting.profiles，區域切換時由運行端選用；各 Toon 有陰影色、閾值、柔和度與最低亮度。

**關聯與限制**　方向不可為零，無效值保留原設定。UI 的垂直角稍微避開正上下，降低方位角退化問題。這裡編輯場景光源及 Toon，CSM 陰影品質與 Bloom 等屬共用 Rendering 頁。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_AreaSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_AreaSettings.cpp#L56)

### F282 關卡新建開啟保存與另存

**實作狀態**　Debug 工具已接入

**用途與流程**　NewStage 建立地面與玩家的初始稿，Load 透過 SceneDefinitionLoader 讀入指定檔並預約重建世界；Save／Save as 先請求保存，再於安全更新位置由 SceneDefinitionWriter 編碼與寫入。

**設定位置**　檔案路徑在 Scene Contents 的文字欄指定，初始新關卡路徑為 assets/stage/new_stage.json。

**關聯與限制**　儲存來源是作者配置稿，不回收遊戲中移動或死亡後的狀態。共用角色、渲染、音效等設定不隨關卡 Save 一起寫入。此處使用路徑文字欄，沒有原生作業系統檔案選擇器。

**主要實作**　[Source/Tools/Editor/Scene/SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/SceneEditor.cpp#L164)

### F283 未保存與覆寫確認

**實作狀態**　Debug 工具已接入

**用途與流程**　RequestFileAction 檢查編輯稿修改狀態；執行 New／Open 前，未保存的關卡變更會開啟確認視窗。Save as 指向不同且已存在的路徑時，也先確認再排入寫入要求。

**設定位置**　未保存標記由 SceneEditor 與各共用設定面板分別維護；檔案是否存在以 AssetPath 解析後檢查。

**關聯與限制**　這不是全功能版本控制或自動備份。Continue 允許繼續原操作，Cancel 保留目前稿；不會自動幫所有共用設定按 Save。路徑解析或存在性檢查失敗時會取消動作並顯示錯誤。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp#L178)

### F284 安全套用配置變更

**實作狀態**　Debug 工具已接入

**用途與流程**　SetDefinition 將候選稿編碼後，再走 SceneDefinitionLoader::Decode 驗證；成功才標記 ApplyPending。Game 在物件走訪前呼叫 SceneEditor::Update，由 SceneDefinitionApplier::ApplyChanges 比較及套用新增、刪除和修改。

**設定位置**　配置結果仍由 stage Save 決定是否寫檔，未保存的有效變更可保留在目前編輯稿。

**關聯與限制**　套用失敗會改回 Applier 的已接受配置，避免把無效候選寫入檔案。遊玩造成的敵人死亡不因無關參數變更而復活。這套機制延後修改世界，並未實作 Undo／Redo 歷史。

**主要實作**　[Source/Tools/Editor/Scene/SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/SceneEditor.cpp#L118)

### F285 Lucian 動作與移動參數編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Actions 頁依 LucianActionTable 建立清單，編輯起速、最高速、加減速、轉向速度、跳躍初速、方向記憶與閃避曲線。GetFieldUsage 讓當前動作沒有讀取的欄位灰化，避免誤認所有值都有效。

**設定位置**　設定稿存在 LucianSettingsEditor.ActionSettings，Save 寫回 assets/settings/lucian.json 的動作部分。

**關聯與限制**　修改欄位本身只更動稿；Apply／Save 才排入安全套用。角色需存活且接地，並通過動作與動畫相容性檢查；成功會中止目前動作、重建相關播放及事件資源。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianSettings.cpp#L641)

### F286 階段播放與蓄力等級編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Phases and playback 可改既有階段的動畫、速度、開始停止比例、時間上限、前進距離及專屬位移；Charge levels 可新增刪除蓄力門檻並設定各等級傷害與反應。

**設定位置**　動作的 phases、playback 與 chargeLevels 隨 lucian.json 保存，資料有效性由 ActionSettings 驗證。

**關聯與限制**　盤點修正　介面顯示階段名稱及 End 規則，但沒有任意新增刪除階段或更改 End 的按鈕。蓄力門檻需正值遞增，只有允許 Hold 的動作使用；它不是可視化建立任意新動作的系統。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianSettings.cpp#L212)

### F287 接續規則編輯與順序調整

**實作狀態**　Debug 工具已接入

**用途與流程**　DrawTransitions 編輯 Input、Target、動作或階段窗口、接地與方向條件、BufferSeconds 及長按門檻，可新增刪除規則，Move up 改變優先順序。一般狀態使用 Free transitions，排他動作使用自己的列表。

**設定位置**　對應 lucian.json 的 freeTransitions 與各動作 transitions，規則列表順序即正式輸入的優先序。

**關聯與限制**　只允許既有且標記可作接續目標的動作，未提供新 C++ 狀態產生器。修改後須 Apply／Save 通過驗證；動作開始條件仍由程式管理，單改 JSON 無法繞過二段跳次數等限制。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianSettings.cpp#L517)

### F288 判定音效與粒子事件編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Events 頁可新增刪除事件，選 HitboxOn／Off、Sound、Effect 或 Just evade area hit，再設定作用階段、時間基準、時間與循環重複。音效及特效名稱由實際資料檔讀入清單，避免只輸入自由字串。

**設定位置**　事件保存於 lucian.json；名稱列表取自 sounds.json 與 particles.json，可按 Reload sound / effect lists 更新。

**關聯與限制**　非攻擊動作不提供一般 Hitbox 選項；不存在的資源以警告顯示。事件作用於正式動作播放，預覽不會執行戰鬥命中。特效事件還可編輯偏移，實際生命週期見第九章。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianSettings.cpp#L382)

### F289 動畫素材與 Foot IK 開關編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Animations 頁可改素材檔名、循環、每動畫 Foot IK 開關及搜尋範圍、模型 Yaw 補正。播放速度與區間在 Actions 頁設定；ApplyEditorSettings 先準備新的動畫控制器，再安全取代目前控制器。

**設定位置**　素材定義 Save 寫入 assets/animation_settings/lucian_animations.json，檔名相對於 Lucian 的 Anim 素材目錄。

**關聯與限制**　盤點修正　Debug 套用會重建控制器，因此能更換素材檔；一般 SetAnimationDefinitions 對已載入素材檔名變更仍有拒絕條件。Apply 需角色存活且接地，資源或事件驗證失敗時保留目前狀態。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianSettings.cpp#L750)

### F290 動畫配對轉場編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Lucian Editor 的轉場頁選 From／To，編輯 Immediate／Early Exit Time、退出點、混合秒數、Linear／SmoothStep 及 Preserve Current Pose。可重設單一配對或全部配對，並顯示播放與混合時間軸。

**設定位置**　資料由 SceneEditor 保存於 assets/animation_settings/lucian_animation_transitions.json，共用預設與配對差異分開處理。

**關聯與限制**　轉場控制的是動畫顯示方式；正式攻擊取消或連段窗口仍由 Actions 接續規則決定。此版本面板只有 Immediate／Early Exit Time，沒有 After Exit Time 選項，舊 README 的描述不可直接套用。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianAnimationEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianAnimationEditor.cpp#L247)

### F291 動畫與轉場預覽

**實作狀態**　Debug 工具已接入

**用途與流程**　Play From State 啟動選取角色的預覽；Start Blend To Target 要求目標轉場，Preview Time 可定位 0至1。Stop Preview 返回角色目前模式的待機，關閉工具或切換角色也會收掉預覽。

**設定位置**　預覽讀取最後套用的動畫與轉場設定；未 Apply 的 Actions／Animations 編輯稿不直接決定顯示。

**關聯與限制**　預覽期間停止該角色的操作與移動，使用實時間推進動畫，不執行一般攻擊事件；其他世界物件是否前進仍由 F1／Pause 控制。此工具不編輯 FBX 內的關鍵影格或輸出新動畫素材。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianAnimationEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianAnimationEditor.cpp#L324)

### F292 Foot IK 裙布及彈簧參數編輯

**實作狀態**　Debug 工具已接入，需區分套用時機

**用途與流程**　Body 頁即時套用耳朵彈簧、裙子骨骼彈簧、網格裙布及腿部碰撞半徑，可同時編輯兩方案，實際顯示方案由玩家選項決定。Foot IK 共通值則位於 Lucian shared 頁，含位置旋轉權重、搜尋範圍與骨盆下降。

**設定位置**　兩組資料均保存於 lucian.json，但 Body 呼叫 SaveBodySettings，Foot IK 隨 SaveCombatSettings 保存。

**關聯與限制**　盤點修正　Body 的裙與耳參數即時生效；共通 Foot IK 保存後需要重啟關卡。每動畫 IK 開關與範圍在 F289。不能將這三個編輯入口概括為全部即時生效。

**主要實作**　[Source/Tools/Editor/Character/ImGui_LucianSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_LucianSettings.cpp#L817)

### F293 近戰與遠距離敵人參數編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Combat Settings 以各自編輯稿讀取兩種敵人資料，可調體力、Body、移動與命中反應，以及近戰繞障／放電、遠程射擊選項。Save 寫檔，Save and restart stage 進一步預約關卡重建。

**設定位置**　資料分別在 assets/settings/enemy_robot.json 與 enemy_robot_ranged.json。

**關聯與限制**　既有敵人不因 Save 立即重讀建構資料，需重新生成。未被目前 AI 選用的動作集中到 Not chosen by the current AI 區塊；能調參不表示 AI 會自動選該動作。

**主要實作**　[Source/Tools/Editor/Character/ImGui_CombatSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_CombatSettings.cpp#L268)

### F294 敵方動畫彈幕與子彈外觀編輯

**實作狀態**　Debug 工具已接入，需區分套用時機

**用途與流程**　敵方動畫頁調素材、速度、循環與事件；Bullets 頁調波數、發數、扇形角度、瞄準方法及速度壽命，另調 Core／Rim、Fresnel、雜訊、假光照、混合方式與命中特效。

**設定位置**　分別寫入 enemy_robot_animations.json、bullet_patterns.json 與 bullet_styles.json。

**關聯與限制**　盤點修正　敵人動畫與射擊 pattern 要重啟關卡才套到既有敵人；子彈 style 成功保存後會呼叫 BulletManager::Initialize 立即重讀。兩份子彈檔分別保存，部分失敗會明確提示，沒有跨檔原子交易。

**主要實作**　[Source/Tools/Editor/Character/ImGui_CombatSettings.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/ImGui_CombatSettings.cpp#L534)

### F295 渲染及角色外觀編輯

**實作狀態**　Debug 工具已接入

**用途與流程**　Rendering 頁直接編輯陰影與後處理 Pipeline，包含 Tone Mapping、Bloom、Color Grading、FXAA 與各類型描邊。Lucian 共用頁另外提供 Face SDF、臉部外部投影與 Alpha Dither，修改後交由角色或 Renderer 使用。

**設定位置**　共用設定保存於 assets/settings/rendering.json，角色外觀、描邊及其他渲染段落分別由對應 Writer 更新。

**關聯與限制**　描邊是每種類型共用，Tint 才屬於單一配置物件。玩家陰影品質偏好可覆蓋作者品質，因此改作者品質未必立即改變畫面。GPU 資源變更失敗時保留既有有效資源。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp#L356)

### F296 套用保存重新載入與重啟

**實作狀態**　Debug 工具已接入

**用途與流程**　編輯工具將欄位稿、執行中值與磁碟檔分開。Lucian 動作／動畫使用 Request 後於 Update 套用，Save 會先套用再寫檔；場景與共用設定則各有自己的 Save／Reload，需重建者提供 Restart stage。

**設定位置**　關卡、lucian.json、動畫定義、轉場、rendering、敵人與子彈檔各自保存，沒有統一按鈕寫入所有設定。

**關聯與限制**　若動作已套用但寫檔失敗，訊息會標示 Applied, but save failed 並保留未保存標記。Reload 失敗保留有效舊值與原檔。此項是保存工作流程索引，具體功能仍應依前面各項的生效條件判讀。

**主要實作**　[Source/Tools/Editor/Character/LucianSettingsEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Character/LucianSettingsEditor.cpp#L24)

# 第十七章 偵錯與效能觀察

本章涵蓋 F297至F307。工具讀取目前世界的狀態，提供可視化或開發輸入；除特別指出的測試操作外，觀察面板不直接改變遊戲規則。所有接入均受 Debug／Release 邊界控制。

主要流程為 Game 收集輸入及上一幀效能資料，更新世界後讓 DebugManager 準備 ImGui；繪製時再顯示 Gizmos、執行狀態與工具面板。F2 管理三維提示，F3 管理工具視窗，兩者狀態獨立。編輯操作另見第十六章。

### F297 F3 開發工具視窗切換

**實作狀態**　Debug 工具已接入

**用途與流程**　Game 在讀完輸入後處理 TogglePerformance，呼叫 DebugManager::ToggleVisible。顯示時繪製 Scene Contents、Inspector、Runtime、Performance 等面板；隱藏時保留 DockSpace 的生命週期與各面板狀態。

**設定位置**　F3 對應開發操作；整體 visible 值保存在執行檔旁 config/debug.json。

**關聯與限制**　F3 只控制工具視窗，不會自動啟用 F1 編輯模式或停止世界。Gizmos 的 F2 狀態獨立；F1 的狀態提示即使 F3 關閉也能顯示。Release 不建立 DebugManager 或 ImGui 接入。

**主要實作**　[Source/Tools/Debug/DebugManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/DebugManager.cpp#L220)

### F298 工具停靠版面與保存

**實作狀態**　Debug 工具已接入

**用途與流程**　ImGui_ToolLayout 建立左右及下方 DockSpace，支援拖曳分頁、合併停靠與遊戲視窗內浮動；Windows 選單可重開面板及 Reset layout。尺寸改變時調整停靠區，浮動視窗超出邊界時移回有效區。

**設定位置**　DebugManager 將原生 ImGui 版面字串、版面版本及面板開關一起保存到 config/debug.json。

**關聯與限制**　使用單一 OS 主視窗，未啟用獨立平台視窗。F3 隱藏不重置使用者配置；讀取設定失敗時禁止覆寫原壞檔。重設版面恢復預設開關與停靠位置，不重設角色或渲染參數。

**主要實作**　[Source/Tools/ImGui_ToolLayout.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/ImGui_ToolLayout.cpp#L86)

### F299 F2 Gizmos 與分類開關

**實作狀態**　Debug 工具已接入

**用途與流程**　F2 切換 m_IsGizmosVisible，Gizmos 面板另外保存 Colliders、Triggers、Foot IK、Area bounds、Selection highlight 與 Model normals 六種選擇。IsGizmoEnabled 同時檢查整體開關與分類。

**設定位置**　目前分類及 Normal length 保存在 DebugManager 執行狀態；F2 開關可從 Gizmos 面板操作。

**關聯與限制**　F2 隱藏時保留分類，重新顯示可延續原選擇。這些分類與法線線長沒有出現在 debug.json 的保存內容，因此不能視為跨次執行偏好。F3 隱藏面板也不等於停止 Gizmos。

**主要實作**　[Source/Tools/Debug/Gizmos/ImGui_Gizmos.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/Gizmos/ImGui_Gizmos.cpp#L9)

### F300 碰撞形狀線框

**實作狀態**　Debug 工具已接入

**用途與流程**　DebugManager::DrawGizmos 走訪作用中的世界物件，把每個 Collider 交給 GizmoDrawer；CollisionDebugDrawer 依 Segment、Plane、Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad 建立世界線段，再投影到螢幕。

**設定位置**　圓形與曲面線段分割數保留於 CollisionDebugDrawer 的演算法常數，顏色依一般碰撞或 Trigger 類型區別。

**關聯與限制**　線框可穿透一般物件，沒有和模型法線相同的場景深度測試。無限 Plane 用有限圖形示意；顯示能力不代表任意兩種碰撞形狀配對都已具備運算支援。

**主要實作**　[Source/Tools/Debug/DebugManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/DebugManager.cpp#L253)

### F301 Trigger Area 與選取標示

**實作狀態**　Debug 工具已接入

**用途與流程**　一般 Trigger 以黃色顯示，Area 範圍以藍色 AABB 顯示，選取物件或區域則疊加醒目線框。即使 Area 類別關閉，Selection 類別仍可單獨標出選中區域。

**設定位置**　SceneEditor 的選取種類與配置 ID 決定高亮對象，DrawGizmos 每次重新取得目前世界物件。

**關聯與限制**　建築物複合 Collider 額外顯示模型編號與碰撞體序號，順序對應 building_colliders.json，方便定位手工修改。此標示不提供拖曳控制、碰撞體編輯或自動修正，與 F269 的射線選取用途分開。

**主要實作**　[Source/Tools/Debug/DebugManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/DebugManager.cpp#L285)

### F302 Foot IK 判定結果視覺化

**實作狀態**　Debug 工具已接入

**用途與流程**　DebugManager 向存活的 Lucian 取得 GetFootIKDebugLegs，把 IK 實際使用的搜尋範圍、探測點、面法線及最終腳部結果交給 DrawFootIK。顏色區分已補正、找到面但未套用，以及沒有找到面。

**設定位置**　Gizmos 的 Foot IK 分類控制顯示，實際搜尋和接觸範圍由 lucian.json 及每動畫 Foot IK 設定決定。

**關聯與限制**　使用求解時記錄的資料，不在顯示階段另算另一套假設結果。關閉分類不會停用 IK；啟用顯示也不會強制角色在空中套用 IK。腿部求解與骨盆修正詳見第七章。

**主要實作**　[Source/Tools/Debug/DebugManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/DebugManager.cpp#L63)

### F303 模型頂點法線顯示

**實作狀態**　Debug 工具已接入

**用途與流程**　Game 在世界模型繪製前根據 Normals 分類設定 Renderer，Mesh 繪製路徑將既有頂點及骨骼姿勢交給專用 Shader，使用 Geometry Shader 生成法線線段。線根與尖端採不同顏色辨識方向。

**設定位置**　Gizmos 面板可改 Normal length，範圍為 0.005至0.2 世界單位；值只留在目前執行。

**關聯與限制**　法線讀取場景深度，骨骼模型沿用當幀姿勢；UV 接縫處的重複頂點各自顯示。粒子、Billboard 與 UI 不在此路徑。繪製後恢復 Shader、拓樸及 GPU 狀態，避免干擾後續物件。

**主要實作**　[Source/Graphics/Device/Renderer.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Device/Renderer.cpp#L391)

### F304 攝影機與光照執行值觀察

**實作狀態**　Debug 工具已接入

**用途與流程**　Runtime Camera 顯示目前 Camera 位置、目標、FOV、裁切距離及選中的 Profile；Runtime Lighting 顯示目前 Area、光照與鏡頭 Profile、Ambient、Diffuse、方向及 Body／Face Toon 分界。

**設定位置**　兩個面板從 CameraManager 與目前 Scene 直接查詢即時值，可按 Edit this profile 跳轉到對應 Inspector。

**關聯與限制**　這些顯示值反映運行中結果，並不直接代表磁碟已保存內容。一般遊戲相機與光照要到 Profile 頁修改；偵測為 FreeCameraController 時，攝影機面板才額外提供自由鏡頭直接調整。

**主要實作**　[Source/Tools/Debug/ImGui_CameraDebug.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/ImGui_CameraDebug.cpp#L60)

### F305 角色運行診斷與死亡測試

**實作狀態**　Debug 工具已接入

**用途與流程**　Inspector 的 Runtime diagnostics 顯示目前位置、Active、Health；Lucian 另顯示接地、Velocity、正式動畫與先行顯示動畫進度。選取 ID 每幀重新找到世界物件，已被刪除時改顯示配置仍被保留。

**設定位置**　診斷本身不保存設定；另有 DebugPlayerDeath 操作，鍵盤 F8 在一般遊戲控制且玩家存活時，以目前 HP 為傷害觸發死亡流程。

**關聯與限制**　盤點修正　面板標為 Action 的欄位實際呼叫 GetAnimationState，不能當成完整動作控制器狀態表。F8 是先前清單未單列的測試入口，併在本索引說明，Release 沒有此操作。

**主要實作**　[Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp#L494)

**使用端補充**　[F8 輸入對應](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L163)，[死亡測試入口](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L347)

### F306 效能解析度與 GPU 資訊

**實作狀態**　Debug 工具已接入

**用途與流程**　Performance 面板顯示 FPS、幀時間、CPU update、CPU render、Present／VSync 等待、畫面解析度與實際 Adapter 名稱。Game 以 steady_clock 分段量測，DebugManager 以累積時間和幀數每約半秒更新 FPS。

**設定位置**　數值由每幀 FramePerformance 傳入，版面開關隨工具設定保存，沒有額外效能取樣檔。

**關聯與限制**　CPU render 包含 CPU 端繪圖提交及 ImGui，Present 另計；數字不能解讀為 GPU 各 Pass 的實際耗時。顯示通常是上一幀結果，尚未見 GPU timestamp query、效能歷史圖或匯出報表功能。

**主要實作**　[Source/Tools/Debug/ImGui_Performance.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/ImGui_Performance.cpp#L7)

### F307 Assimp 報告與快速切換場景

**實作狀態**　混合索引，報告為可選診斷能力，場景切換已接入

**用途與流程**　AssimpSceneReport::Write 可將模型摘要、節點階層、Mesh、材質、動畫與內嵌貼圖資訊寫到模型旁的 .assimp.txt。另一個獨立開發操作是上排 0，經 ChangeToNextScene 預約 TITLE、GAME、RESULT 循環。

**設定位置**　報告開關為 AssimpModelLoader::ImportOptions.IsReportWritingEnabled，預設 false；場景切換按鍵寫於 Debug InputActions。

**關聯與限制**　盤點修正　目前全 Source 未見將報告開關設為 true 的正常資源載入呼叫，不能說一般遊戲會自動產生報告。0 鍵只在未讀取且流程允許時生效。這個舊索引合併了兩個不同能力，保留編號並分別標明狀態。

**主要實作**　[Source/Tools/Debug/AssimpSceneReport.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Tools/Debug/AssimpSceneReport.cpp#L303)

**使用端補充**　[報告開關預設關閉](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AssimpModelLoader.h#L15)，[一般資源載入未開啟報告](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Resource/ResourceManager.cpp#L133)，[0 鍵切換場景](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L283)

