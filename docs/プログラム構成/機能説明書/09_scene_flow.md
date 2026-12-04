# 第 9 章　場景、關卡與遊戲流程

目前流程是 **標題展示（TitleShowcase）→ Loading → Game →（Goal）勝利演出 → Result → 標題展示**。玩家死亡則進 Game Over，可重試或前往 Result。

## 9.1 場景切換與 Loading

要求切換場景時只是登記，等到下一次更新的安全位置才真正切換，所以物件或 UI 的回呼裡可以放心要求換場景。需要預載的場景會先顯示 Loading 畫面，在背景執行緒讀資源。

- **使用技巧**：延後切換（Pending Scene，避免物件在自己的回呼中被銷毀）；非同步載入（`std::async` 背景執行緒 + DX11 Deferred Context，詳見 11.2）；先讓 Loading 畫面至少顯示一幀再開始載入。
- **限制**：世界物件的建立仍在主執行緒。初始化失敗不會回到舊場景。
- **實作**：[SceneManager.cpp](../../../Source/Scene/SceneManager.cpp)

Loading 依序播放圖集的各幀。`SpriteMaskPS` 取貼圖紅色通道作為遮罩，再乘上頂點顏色的不透明度來繪製 Sprite。[Loading 實作](../../../Source/UI/Loading/LoadingScreen.cpp) · [遮罩 Shader](../../../shader/SpriteMaskPS.hlsl)

- **設定**：`loading.texture`、`columns`、`rows`、`frameCount`、`frameWidth`、`frameHeight`、`paddingPixels`、`framesPerSecond`、`displaySize`（`scene_flow.json`）。`prompt.loadErrorReturnToTitle`（`ui_text.json`）。[第 13 章](13_settings_data.md)

## 9.2 標題展示場景

遊戲啟動後進入的畫面。Lucian 在場景中自動表演攻擊連段，鏡頭繞著她慢慢轉，畫面只用兩種顏色呈現。暫停選單與 Result 的「回標題」也都回到這裡。

- 表演：從設定的幾組連段中隨機挑一組（不連續重複），以 0.3 倍速播放；播完或超過時間上限就淡出，換下一組再淡入。
- 操作：開始鍵（P 或手把 Menu）進入遊戲；IJKL 或右搖桿旋轉光源方向；Q／E 或 LB／RB 切換配色；Quit 離開遊戲。
- 開場時畫面從全黑淡入；播放專用的開場 BGM。

- **使用技巧**：
  - **重用玩家的動作系統**——場景每幀把「假輸入」與要開始的動作交給 `LucianCharacter::UpdateActionPresentation()`，連段、長按派生、蓄力、物理與動畫都走和正式遊戲相同的程式，不另寫一套演出。演出期間不播動作音效、不啟動事件粒子、無人機不射擊。
  - 雙色 Toon（見 6.1）加描邊；Face SDF 關閉；地面設成全透明，只留下碰撞讓角色站立。
  - 角色的淡入淡出用演出不透明度，和死亡淡出共用同一個入口（Alpha Dither，見 6.3）。
  - 裙子固定用骨骼彈簧方案，不改動玩家的設定。
  - 鏡頭是簡單的等速環繞（yaw 隨時間增加，位置用球面座標算出）。
  - 開場黑幕的淡入進度用 SmoothStep。
- **設定**：`stagePath`、`overlayTexture`、`timeScale`、`fadeInSeconds`、`fadeOutSeconds`、`minShowSeconds`、`maxShowSeconds`、`cameraDistance`、`pitchDegrees`、`orbitDegreesPerSecond`、`lightDirection`、`palettes`、`performances`（`title_showcase_settings.json`）。`objects`（`title_showcase_stage.json`）。`TitleShowcaseBgm`（`sounds.json`）。[第 13 章](13_settings_data.md)
- **限制**：舊的 `TitleScene`（靜態背景圖 + 開始鍵）仍保留在程式中，目前只有兩條路會到：關卡讀取失敗後按 Pause 返回，以及 Debug 的場景循環鍵。
- **實作**：[TitleShowcaseScene.cpp](../../../Source/Scene/Scenes/TitleShowcaseScene.cpp)、[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)、[TitleScene.cpp](../../../Source/Scene/Scenes/TitleScene.cpp)

## 9.3 Game 與 Result 場景

`GameScene` 建立關卡與 HUD，並在進入時把音樂從標題曲換成遊戲共用 BGM。它只協調關卡規則與光照，物件的移動與碰撞由 `Game` 統一排程。`ResultScene` 顯示結果背景，按鍵回標題。標題進遊戲與 Result 回標題用同一組決定鍵（`StartGame`）：鍵盤 P／Enter、手把 START／A；Esc 在標題是結束遊戲，所以不放進這組。

- **使用技巧**：場景只做協調，世界物件集中在 `ObjectManager`；BGM 切換時，若要求的曲子已經在播就不重播（重試時音樂不會從頭開始）。
- **限制**：Result 沒有分數、時間或擊破數統計。
- **實作**：[GameScene.cpp](../../../Source/Scene/Scenes/GameScene.cpp)、[ResultScene.cpp](../../../Source/Scene/Scenes/ResultScene.cpp)、[Game.h](../../../Source/Core/Game.h)

- **設定**：`titleTexture`、`resultTexture`、`backgroundMusic`（`scene_flow.json`）。`prompt.returnToTitle`（`ui_text.json`）。[第 13 章](13_settings_data.md)

## 9.4 關卡 JSON 的載入與建立

每個關卡都有地形、建築、玩家、敵人與 Goal 的配置。Area 依位置切換鏡頭、光照與移動設定。

- **使用技巧**：依地形、玩家、會參照玩家的敵人與 Goal 的順序建立物件。配置可以指定[貼圖圖集平台](06_rendering.md#platform-atlas)或[純碰撞平台](08_collision_terrain.md#89-純碰撞平台)。
- **初始化分工**：Applier 先套用出生 Transform／相機互動，再呼叫物件初始化，最後套用外觀與啟用狀態並登錄世界。物件自身透過資源層取得模型、shader、貼圖並組裝元件；場景初始化失敗由 `SceneManager` 清除半成品。一般物件的 `Initialize()` 不是通用重設 API。
- **設定**：`objects`、`playerId`、`stageAreas`、`camera`、`lighting`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **實作**：[依配置建立物件](../../../Source/Scene/Definition/SceneDefinitionApplier.cpp)

## 9.5 Area：依位置切換鏡頭、光照與移動模式

關卡可以劃分多個區域。玩家走進某個區域，就套用該區域指定的鏡頭 Profile、光照 Profile 與移動模式；離開所有區域則回到關卡預設值。

- **使用技巧**：**AABB（Bounding Box）包含判定**——檢查玩家座標是否在區域的軸對齊包圍盒內；重疊時比優先順位，同順位取定義順序較後者；只有選到的區域改變時才重新套用設定。
- **設定**：`stageAreas`、`priority`、`cameraProfileId`、`lightingProfileId`、`movementSettings`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **限制**：以玩家原點判定，不是整個膠囊。光照漸變時間使用關卡的 `lightingBlendSeconds`，Area 可覆寫。時間為 0 時立即切換。
- **實作**：[StageAreaController.cpp](../../../Source/Scene/Stage/Area/StageAreaController.cpp)、[GameplayStage.cpp](../../../Source/Scene/Stage/GameplayStage.cpp)

## 9.6 四種移動模式

| 模式 | 行為 |
| --- | --- |
| Free3D | 以鏡頭方向為基準的自由移動 |
| SideAxis | 只能沿指定的水平軸左右移動（橫向捲軸） |
| TopDown2D | 輸入直接對應世界的 X、Z（俯視） |
| Rail | 沿水平直線軌道移動，或用左右輸入沿指定的折線軌道前進、後退 |

- **使用技巧**：Free3D 把輸入乘上鏡頭的 yaw 轉成世界方向；SideAxis 把輸入**投影**到指定軸（向量內積）；直線 Rail 可把偏離軌道的距離換成修正速度。指定折線時，從角色附近的線段決定前進或後退方向，走到轉角後接上下一段，並在端點停住。兩種軌道都經過地形碰撞解算。
- **設定**：`defaultMovementSettings`、`stageAreas[].movementSettings`、`mode`、`moveAxis`、`enableSideAxisHorizontalInput`、`directionHoldSeconds`、`directionHoldBreakAngleDegrees`、`railPoint`、`railAxis`、`enableRailAlign`、`railAlignSpeed`、`railPaths`、`stageAreas[].railPathId`（`assets/stage/*.json`）。`sandglass_route.json` 的 `station_walkway` 由多個 Area 共用。[第 13 章](13_settings_data.md)
- **限制**：折線由點與點之間的線段組成。TopDown2D 只改移動方式，鏡頭要另外配合設定。
- **實作**：[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)（移動輸入的換算與方向保持）、[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

`LucianCharacter` 處理玩家的移動與動作輸入。切換 Area 移動設定，或在 Free3D 中切換鏡頭方向基準時，持續按住原方向可短暫維持原本的世界移動方向。放開輸入、轉動超過設定角度或時間到就解除。相鄰的 SideAxis 區域若都啟用水平輸入，持續按住也會直接轉到下一條軸。[移動輸入](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)

## 9.7 勝利、Game Over 與重試

碰到 Goal 會開始勝利演出（角色動畫、專用鏡頭、音效、壓低 BGM），角色動畫和鏡頭完成後可長按確認進 Result。未按滿時間就放開時，會重新計時。玩家死亡則等死亡演出結束後出現 Game Over 選單，用上下切換選項。選重試時按一下確認重建關卡，選結算時長按確認進 Result。

- **使用技巧**：Goal 是 Trigger 碰撞體；勝利演出用實時間更新，等角色動畫與鏡頭完成後接受確認，勝利音效可在等待確認時繼續播放；選單要等確認鍵先放開才啟用，防止上一段按鍵誤觸；重試是用同一份關卡定義重新建立整個 `GameScene`。
- **設定**：`animation`、`camera`、`sound`、`bgmDucking`（`victory.json`）。`victory`、`gameOver`（`game_ui.json`）。`resultHoldSeconds`（`scene_flow.json`）。`prompt.holdForResult`、`prompt.retry`（`ui_text.json`）。[第 13 章](13_settings_data.md)
- **限制**：沒有檢查點與存檔。
- **實作**：[StageFlowController.cpp](../../../Source/Scene/Stage/Flow/StageFlowController.cpp)、[GameScene.cpp](../../../Source/Scene/Scenes/GameScene.cpp)、[VictoryUI.cpp](../../../Source/UI/HUD/VictoryUI.cpp)、[GameOverUI.cpp](../../../Source/UI/HUD/GameOverUI.cpp)

## 9.8 關卡機關與演出

每關可以用鎖、演出和門配置自己的機關。訓練場的順序如下。

| 關卡資料 | 訓練場例子 |
| --- | --- |
| locks 的 defeatEnemies | training_enemies 等指定的三隻敵人都完成死亡演出並離場後解開。 |
| cutscenes | show_training_gate 等 training_enemies 解開後排入播放。鏡頭轉向門，播到 unlock 時解開 manual 鎖 training_gate。 |
| doors | training_court_gate_door 等 training_gate 解開，接著讓 training_court_gate 平台下沉、震動和冒煙。 |

演出可用 camera、unlock、wait 和 cameraBack 步驟。一般世界更新在演出期間暫停，門仍可移動。允許跳過的演出可長按確認略過，暗轉時會執行剩餘的解鎖步驟，讓正在開啟的門到達終點。訓練場演出結束後回到遊玩，勝利演出結束後進入等待確認。

StageMechanismController 負責鎖的判定、解鎖狀態、門和等待播放的關卡演出。GameplayStage 安排一般遊玩與演出期間的更新順序。關卡演出與勝利演出共用 CutsceneSystem，一次播放一段。

- **關卡設定**：locks、cutscenes、doors。演出與門透過 lockId 引用鎖，門透過 objectId 指向平台。[訓練場設定](../../../assets/stage/sandglass_route.json)
- **跳過設定**：scene_flow.json 的 cutsceneSkip 控制長按及暗轉時間，game_ui.json 的 cutsceneSkip 控制提示外觀。[設定資料](13_settings_data.md#134-ui音效與場景流程)
- **實作**：[機關控制器](../../../Source/Scene/Stage/Flow/StageMechanismController.cpp) · [共用演出播放器](../../../Source/Scene/Stage/CutsceneSystem.h) · [F3 編輯](12_editor_debug.md#1211-機關與足跡編輯)
