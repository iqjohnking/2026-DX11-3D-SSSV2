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
