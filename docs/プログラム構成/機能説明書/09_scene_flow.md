# 第 9 章　場景、關卡與遊戲流程

目前流程是 **標題展示（TitleShowcase）→ Loading → Game →（Goal）勝利演出 → Result → 標題展示**。玩家死亡則進 Game Over，可重試或前往 Result。

## 9.1 場景切換與 Loading

要求切換場景時只是登記，等到下一次更新的安全位置才真正切換，所以物件或 UI 的回呼裡可以放心要求換場景。需要預載的場景會先顯示 Loading 畫面，在背景執行緒讀資源。

- **使用技巧**：延後切換（Pending Scene，避免物件在自己的回呼中被銷毀）；非同步載入（`std::async` 背景執行緒 + DX11 Deferred Context，詳見 11.2）；先讓 Loading 畫面至少顯示一幀再開始載入。
- **限制**：世界物件的建立仍在主執行緒。初始化失敗不會回到舊場景。
- **實作**：[SceneManager.cpp](../../../Source/Scene/SceneManager.cpp)

Loading 依序播放圖集的各幀。`SpriteMaskPS` 取貼圖紅色通道作為遮罩，再乘上頂點顏色的不透明度來繪製 Sprite。[Loading 實作](../../../Source/UI/Loading/LoadingScreen.cpp) · [遮罩 Shader](../../../shader/SpriteMaskPS.hlsl)


## 9.2 標題展示場景

遊戲啟動後進入的畫面。Lucian 在場景中自動表演攻擊連段，鏡頭繞著她慢慢轉，畫面只用兩種顏色呈現。暫停選單與 Result 的「回標題」也都回到這裡。

- 表演：從設定的幾組連段中隨機挑一組（不連續重複），以慢動作播放；播完或超過時間上限就淡出，換下一組再淡入。
- 操作：開始鍵（P 或手把 Menu）進入遊戲；IJKL 或右搖桿旋轉光源方向；Q／E 或 LB／RB 切換配色；Quit 離開遊戲。
- 開場時畫面從全黑淡入；播放專用的開場 BGM。

- **使用技巧**：
  - **重用玩家的動作系統**——場景每幀把「假輸入」與要開始的動作交給 `LucianCharacter::UpdateActionPresentation()`，連段、長按派生、蓄力、物理與動畫都走和正式遊戲相同的程式，不另寫一套演出。演出期間不播動作音效、不啟動事件粒子、無人機不射擊。
  - 雙色 Toon（見 6.1）加描邊；Face SDF 關閉；地面設成全透明，只留下碰撞讓角色站立。
  - 角色的淡入淡出用演出不透明度，和死亡淡出共用同一個入口（Alpha Dither，見 6.3）。
  - 裙子固定用骨骼彈簧方案，不改動玩家的設定。
  - 鏡頭是簡單的等速環繞（yaw 隨時間增加，位置用球面座標算出）。
  - 開場黑幕的淡入進度用 SmoothStep。
- **限制**：舊的 `TitleScene`（靜態背景圖 + 開始鍵）仍保留在程式中，目前只有兩條路會到：關卡讀取失敗後按 Pause 返回，以及 Debug 的場景循環鍵。
- **實作**：[TitleShowcaseScene.cpp](../../../Source/Scene/Scenes/TitleShowcaseScene.cpp)、[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)、[TitleScene.cpp](../../../Source/Scene/Scenes/TitleScene.cpp)

## 9.3 Game 與 Result 場景

`GameScene` 建立關卡與 HUD，並在進入時把音樂從標題曲換成遊戲共用 BGM。它只協調關卡規則與光照，物件的移動與碰撞由 `Game` 統一排程。`ResultScene` 顯示結果背景，按鍵回標題。標題進遊戲與 Result 回標題用同一組決定鍵（`StartGame`）：鍵盤 P／Enter、手把 START／A；Esc 在標題是結束遊戲，所以不放進這組。

- **使用技巧**：場景只做協調，世界物件集中在 `ObjectManager`；BGM 切換時，若要求的曲子已經在播就不重播（重試時音樂不會從頭開始）。
- **限制**：Result 沒有分數、時間或擊破數統計。
- **實作**：[GameScene.cpp](../../../Source/Scene/Scenes/GameScene.cpp)、[ResultScene.cpp](../../../Source/Scene/Scenes/ResultScene.cpp)、[Game.h](../../../Source/Core/Game.h)


## 9.4 關卡 JSON 的載入與建立

每個關卡都有地形、建築、玩家、敵人與 Goal 的配置。Area 依位置切換鏡頭、光照與移動設定。

- **使用技巧**：依地形、玩家、會參照玩家的敵人與 Goal 的順序建立物件。配置可以指定[貼圖圖集平台](06_rendering.md#platform-atlas)或[純碰撞平台](08_collision_terrain.md#89-純碰撞平台)。
- **初始化分工**：Applier 先套用出生 Transform／相機互動，再呼叫物件初始化，最後套用外觀與啟用狀態並登錄世界。物件自身透過資源層取得模型、shader、貼圖並組裝元件；場景初始化失敗由 `SceneManager` 清除半成品。一般物件的 `Initialize()` 不是通用重設 API。
- **實作**：[依配置建立物件](../../../Source/Scene/Definition/SceneDefinitionApplier.cpp)

## 9.5 Area：依位置切換鏡頭、光照與移動模式

關卡可以劃分多個區域。玩家走進某個區域，就套用該區域指定的鏡頭 Profile、光照 Profile 與移動模式；離開所有區域則回到關卡預設值。

- **使用技巧**：**AABB（Bounding Box）包含判定**——檢查玩家座標是否在區域的軸對齊包圍盒內；重疊時比優先順位，同順位取定義順序較後者；只有選到的區域改變時才重新套用設定。
- **限制**：以玩家原點判定，不是整個膠囊。光照依關卡或 Area 的規則漸變，也能立即切換。
- **實作**：[StageAreaController.cpp](../../../Source/Scene/Stage/Area/StageAreaController.cpp)、[StageController.cpp](../../../Source/Scene/Stage/StageController.cpp)

## 9.6 四種移動模式

| 模式 | 行為 |
| --- | --- |
| Free3D | 以鏡頭方向為基準的自由移動 |
| SideAxis | 只能沿指定的水平軸左右移動（橫向捲軸） |
| TopDown2D | 輸入直接對應世界的 X、Z（俯視） |
| Rail | 沿水平直線軌道移動，或用左右輸入沿指定的折線軌道前進、後退 |

- **使用技巧**：Free3D 把輸入乘上鏡頭的 yaw 轉成世界方向；SideAxis 把輸入**投影**到指定軸（向量內積）；直線 Rail 可把偏離軌道的距離換成修正速度。指定折線時，從角色附近的線段決定前進或後退方向，走到轉角後接上下一段，並在端點停住。兩種軌道都經過地形碰撞解算。
多個 Area 可以共用同一條折線軌道。在 F3 編輯軌道後，引用它的 Area 會一併使用更新後的路徑。 [Area 與軌道編輯](12_editor_debug.md#124-area-與鏡頭光照-profile)
- **限制**：折線由點與點之間的線段組成。TopDown2D 只改移動方式，鏡頭要另外配合設定。
- **實作**：[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)（移動輸入的換算與方向保持）、[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

`LucianCharacter` 處理玩家的移動與動作輸入。切換 Area 移動設定，或在 Free3D 中切換鏡頭方向基準時，持續按住原方向可短暫維持原本的世界移動方向。放開輸入、轉動超過設定角度或時間到就解除。相鄰的 SideAxis 區域若都啟用水平輸入，持續按住也會直接轉到下一條軸。[移動輸入](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)

## 9.7 勝利、Game Over 與重試

碰到 Goal 會開始勝利演出（角色動畫、專用鏡頭、音效、壓低 BGM），角色動畫和鏡頭完成後可長按確認進 Result。未按滿時間就放開時，會重新計時。玩家死亡則等死亡演出結束後出現 Game Over 選單，用上下切換選項。選重試時按一下確認重建關卡，選結算時長按確認進 Result。

- **使用技巧**：Goal 是 Trigger 碰撞體；勝利演出用實時間更新，等角色動畫與鏡頭完成後接受確認，勝利音效可在等待確認時繼續播放；選單要等確認鍵先放開才啟用，防止上一段按鍵誤觸；重試是用同一份關卡定義重新建立整個 `GameScene`。
- **限制**：沒有檢查點與存檔。
- **實作**：[StageFlowController.cpp](../../../Source/Scene/Stage/Flow/StageFlowController.cpp)、[GameScene.cpp](../../../Source/Scene/Scenes/GameScene.cpp)、[VictoryUI.cpp](../../../Source/UI/HUD/VictoryUI.cpp)、[GameOverUI.cpp](../../../Source/UI/HUD/GameOverUI.cpp)

## 9.8 關卡機關與演出

關卡可以用敵人擊倒進度觸發兩種動作。可以指定一扇門直接打開，也可以先播放關卡演出，由演出決定什麼時候開門。條件、動作和目標都能在 F3 配置。 [F3 操作](12_editor_debug.md#1211-機關與足跡編輯)

| 條件 | 何時成立 |
| --- | --- |
| 累計擊倒 | 這次遊玩的擊倒總數達到目標。第一扇門開了以後，擊倒數會繼續累積，後面的門可以使用同一份進度 |
| 指定敵人 | 選取的敵人都已被擊倒。擊倒其他敵人不會代替其中一名守衛 |

敵人確定死亡時就記錄擊倒，每個敵人實體計一次。死亡動畫播完後的移除和編輯器刪除都不會增加擊倒數。每條機關規則在一次遊玩中觸發一次，重開關卡會清除擊倒紀錄與機關狀態，門也回到配置的初始位置。 [關卡進度](../../../Source/Scene/Stage/StageProgress.h) · [機關判定](../../../Source/Scene/Stage/Flow/StageMechanismController.cpp)

門是可放置的場景物件。它開啟時會下沉，碰撞跟著移動，也可搭配晃動和煙霧。機關直接開門與演出中的開門步驟都使用同一個動作。已開啟的門再收到開門要求時，會留在開啟位置。 [門的動作](../../../Source/Object/Terrain/StageDoor.cpp)

訓練場使用指定守衛的條件。守衛全部被打倒後，鏡頭轉向大門，門開始下沉，演出等門到達開啟位置後才切回玩家。門在一般世界更新暫停的演出期間仍會繼續移動。可跳過的演出能長按確認略過，暗轉時，該段演出負責打開的門會直接到達開啟位置。 [訓練場範例](../../../assets/stage/sandglass_route.json) · [演出步驟](../../../Source/Scene/Stage/Flow/StageCutscene.cpp) · [關卡更新](../../../Source/Scene/Stage/StageController.cpp)

需要確認類別的分工與持有關係時，可對照 [場景與關卡類別圖](../設計分析/02_類別圖.md#圖-2場景與關卡)。
