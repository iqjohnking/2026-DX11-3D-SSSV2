# 2026-DX11-3D-SSSV2

独立した DX11 プロジェクト。Visual Studio 2022 17.13 以降または Visual Studio 2026、v143 ツールセット、Windows SDK、C++20 を使用する。C++ によるデスクトップ開発ツールと v143 ツールセットが必要。

Debug は開発ツール版、Release はゲーム本体のみの版（規則は [AGENTS.md](AGENTS.md) の Debug／Release に関する項目を参照）。F1／F2／F3、0 キーによるシーン切り替えなどの開発用ショートカット、ステージエディター、ImGui パネルは Debug のみ提供する。
以下の各段階の章は当時の説明を残している。現在のコードまたは AGENTS.md と異なる場合は、コードと AGENTS.md を優先する。

## 文件入口

文件分類與查證範圍見 [docs/README.md](docs/README.md)。目前的繪製責任、初始化與解耦合界線見 [繪製與初始化架構](docs/architecture/rendering.md)。

## プログラムの流れ

`main.cpp` → `Application::Run()` → `Game::Update()`／`Game::Draw()`。
更新順序は `Game::Update()` にまとめている：

`InputManager` → `InputActions` → シーン切り替えと読み込みの適用 → ポーズ判定 → 追加待ちオブジェクトの追加 → Scene ロジック → オブジェクトと弾の更新 → CollisionSystem の判定／通知 → 削除待ちオブジェクトと弾の解放 → ParticleManager の更新 → CameraManager によるカメラの更新。読み込み、切り替え、ポーズ中は通常のワールド更新を行わない。勝利演出中はシーンが演出を更新し、パーティクルとカメラは実時間で更新する。

Debug 版ではさらに次の処理を行う（Release にはない）。InputActions の後に F3／F2 の切り替えを処理する。シーン切り替えの適用後に 0 キーのシーン切り替え要求と SceneEditor の予約操作を処理する。追加待ちオブジェクトの追加後、SceneBase のロジックより前に F1 の編集モード切り替え（SceneEditor と CameraManager の編集カメラ）を処理する。編集モードの停止中はオブジェクト・弾・衝突・パーティクルの更新を止め、カメラと編集の反映だけを続ける。最後に DebugManager が ImGui の各フレームを準備する。

描画順は Renderer による画面の準備 → HDR ターゲットと ShadowMapPass → 不透明な 3D オブジェクトと弾 → 半透明のオブジェクト、弾、パーティクル → ポストプロセス → World Overlay → オブジェクトとシーンの UI → ゲーム内テキスト → ポーズメニューとそのテキスト → Present。読み込み中は読み込み画面を描画する。Debug 版ではテキストとポーズメニューの後に Gizmos と ImGui 編集パネルを描画する。

下表列出主要檔案，其餘檔案的責任見各章節。

| 檔案 | 責任 |
|---|---|
| `Source/Core/main.cpp` | Windows 入口，建立 App 並呼叫 Run |
| `Source/Core/Application.h`、`Source/Core/Application.cpp` | 視窗、DPI、模式切換、IME、Windows 訊息、主迴圈及關閉確認 |
| `Source/Core/Game.h`、`Source/Core/Game.cpp` | 遊戲更新與繪製順序、CPU 耗時計量及資源生命週期 |
| `Source/Graphics/Device/Renderer.h`、`Source/Graphics/Device/Renderer.cpp` | 高效能 GPU 選擇、DX11 裝置、交換鏈、畫面目標與 Present |
| `Source/Tools/Debug/DebugManager.h`、`Source/Tools/Debug/DebugManager.cpp` | （僅 Debug）ImGui 初始化與每幀流程、F3 面板開關、3D debug 顯示模式及 `config/debug.json` |
| `Source/File/JsonFile.h`、`Source/File/JsonFile.cpp` | UTF-8 JSON 讀寫，寫完暫存檔再取代目標 |
| `Source/File/IniFile.h`、`Source/File/IniFile.cpp` | Windows INI 唯讀函式，提供字串／整數／浮點數／布林值與預設值 |
| `Source/Input/InputManager.h`、`Source/Input/InputManager.cpp` | Microsoft GameInput，鍵盤、滑鼠與各個控制器的每幀狀態 |
| `Source/Input/InputActions.h`、`Source/Input/InputActions.cpp` | 把硬體狀態轉成操作訊號，集中按鍵對應、組合鍵與手把死區 |
| `Source/Scene/SceneManager.h`、`Source/Scene/SceneManager.cpp` | 擁有當前 SceneBase，下一幀開始時套用場景切換 |
| `Source/Scene/SceneBase.h` | 抽象場景基底，負責初始化、切換條件及光源／Toon 資料 |
| `Source/Camera/CameraManager.h`、`Source/Camera/CameraManager.cpp` | 持有相機與控制器、套用 Area 的相機設定；Debug 版提供 F1 編輯模式的編輯相機切換，由 Game 統一安排更新 |
| `Source/Camera/CameraControllerBase.h` | 相機控制器抽象基底，定義接手目前相機與每幀更新 |
| `Source/Camera/CameraArm.h`、`Source/Camera/CameraArm.cpp` | GameplayCameraController 的定位元件，計算支點、臂端偏移、跟隨與線段避障，不持有 Camera 或角色 |
| `Source/Camera/FreeCameraController.h`、`Source/Camera/FreeCameraController.cpp` | 共用自由相機操作，可供開發工具與 Photo Mode 各自建立實例 |
| `Source/Scene/SceneName.h` | TITLE／GAME／RESULT 識別子與顯示名稱 |
| `Source/Scene/Scenes/TitleScene.h`、`Source/Scene/Scenes/GameScene.h`、`Source/Scene/Scenes/ResultScene.h` | 三個具體場景；Title 顯示背景並播放 BGM，GameScene 安排關卡與遊戲 UI，Result 顯示結果背景並提供返回標題 |
| `Source/Object/ObjectBase.h` | 物件更新、繪製、碰撞通知，持有世界座標 Collider |
| `Source/Object/ObjectManager.h`、`Source/Object/ObjectManager.cpp` | 目前世界物件的共用所有權、延後新增／刪除與走訪 |
| `Source/Collision/CollisionSystem.h`、`Source/Collision/CollisionSystem.cpp` | 收集目前世界 Collider，重疊判定、通知與查詢 |
| `Source/Collision/Collider.h`、`Source/Collision/Collider.cpp` | 形狀、用途、啟用狀態與形狀組合分派 |
| `Source/Collision/CollisionGeometry.h`、`Source/Collision/CollisionGeometry.cpp` | 從原專案移植的幾何資料、判定、接觸與 Sweep 計算 |
| `Source/Resource/ResourceManager.h`、`Source/Resource/ResourceManager.cpp` | 貼圖、Shader、模型、動畫、音效資料的共享快取；路徑解析交給 `File/AssetPath` |
| `Source/Scene/Definition/SceneDefinition.h`、`Source/Scene/Definition/SceneDefinitionLoader.*`、`Source/Scene/Definition/SceneDefinitionApplier.*` | 關卡 JSON 的資料、讀取驗證（遊戲與編輯器共用）與物件建立；`SceneDefinitionWriter` 只在 Debug 編譯 |
| `Source/Scene/Stage/GameplayStage.*`、`Source/Scene/Stage/Flow/StageFlowController.*`、`Source/Scene/Stage/Area/StageAreaController.*` | GameplayStage 協調關卡；StageFlowController 判定 Goal 並推進勝利演出；StageAreaController 依玩家位置選出移動、相機與光源設定 |
| `Source/UI/HUD/GameUIManager.*`、`Source/UI/Pause/PauseMenu.*`、`Source/UI/Pause/PauseMenuView.*` | 場景遊戲 UI；暫停選單的操作與畫面 |
| `Source/Graphics/Passes/Shadow/ShadowMapPass.*`、`Source/Graphics/Passes/PostProcess/ToneMappingPass.*`、`Source/Graphics/Settings/RenderingSettingsLoader.*`、`Source/Object/Character/Lucian/Data/LucianRenderingSettings.h` | 三層 CSM 陰影；HDR 描畫目標與 Tone Mapping；`assets/settings/rendering.json` 的讀取與套用（儲存只在 Debug）；Lucian 描畫效果的資料型別 |
| `Source/Scene/Stage/Area/AreaSettings.h` | Area 切換的移動、光源設定（關卡 JSON、編輯器與執行側共用） |
| `Source/Camera/AreaCameraSettings.h` | Area 的相機 Profile，組合 Arm、控制器與視角設定 |
| `Source/Camera/GameplayCameraSettings.h` | 遊戲相機的操作與鎖定構圖設定；`CameraArmSettings` 定義於 `CameraArm.h` |
| `Source/File/JsonData.*` | 資料檔共用的 JSON 讀值：鍵名檢查、型別與有限值檢查、含鍵位置的錯誤訊息、float 的最短十進位輸出 |
| `Source/File/AssetPath.*` | 素材路徑解析（`AssetPath::Resolve()`）：相對路徑換成實際的 UTF-8 絕對路徑，不依賴 GPU 或資源管理 |
| `Source/Camera/CameraInteractionSettings.h`、`Source/Camera/CameraInteractionState.h`、`Source/Camera/CameraInteractionSettingsLoader.*` | 物件與相機的關係（避障、遮擋淡化、距離淡化）的設定值、只給 3D 互動物件持有的執行時狀態，以及關卡 JSON 與 `rendering.json` 共用的讀寫 |
| `Source/Object/Character/Lucian/Data/LucianDataLoader.*`、`Source/Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.*`、`Source/Graphics/Particles/ParticleEffectPresets.*` | 角色與粒子資料檔的讀取，見「資料檔與調整值」 |
| `Source/Tools/Editor/Scene/SceneEditor.*`、`Source/Tools/Editor/`、`Source/Tools/Debug/` 的 ImGui 面板 | （僅 Debug）關卡編輯器與 ImGui 面板，Release 不參與編譯 |
| `Source/Object/Character/Lucian/`、`Source/Graphics/Animation/FootIK.*`、`Source/Graphics/Animation/SkirtCloth.*`、`Source/Graphics/Animation/BoneSpringChain.*`、`Source/Object/Character/PlayerGroundIndicator.*` | Lucian 角色、動作與動畫控制、Foot IK、裙布模擬、骨頭彈簧與著地點表示，見下方 Lucian 各章節 |
| `Source/Object/Character/CharacterBase.*`、`Source/Object/Character/EnemyBase.h`、`Source/Object/Character/EnemyRobot/` | 角色共通的體力與受擊，以及基本敵人 EnemyRobot |
| `Source/Graphics/Particles/ParticleManager.*`、`Source/Graphics/Particles/ParticleEmitter.*` | 粒子的共用所有權與發射要求 |
| `Source/Audio/SoundManager.*`、`Source/Graphics/Text/TextRenderer.*` | XAudio2 音效播放；Direct2D／DirectWrite 的遊戲內文字 |

Game、Renderer、InputManager、InputActions、SceneManager、CameraManager、ObjectManager、CollisionSystem、ParticleManager、ResourceManager、SoundManager 使用 `std::shared_ptr<T> GetInstance()`，每次取得同一個實例；DebugManager 同樣提供，但只在 Debug 編譯。
Game 持有共用的 ObjectManager 與 CollisionSystem，GameScene 經 SceneDefinitionApplier 依關卡配置建立物件，並登錄到同一份目前世界清單。切換場景會清空正式與待加入物件、碰撞歷史、相機追蹤、粒子及關卡配置的對應表，再初始化新 Scene；初始化失敗時清理半成品並回報，不保留舊世界。
共同基底一律以 `Base` 結尾並設為抽象類別。SceneBase 與 ObjectBase 使用純虛擬解構函式，保留可共用的預設行為；只建立具體派生類別。
Shutdown 先清理世界物件與相機，再釋放場景、ImGui、GameInput 與 DX11 資源。JsonFile 是不持有狀態的檔案函式，不是 Manager。

## 關卡流程、勝利與暫停

啟動後先顯示 Title，按 P／手把 Menu 進入遊戲；載入關卡期間顯示 Loading。GameScene 持有 GameplayStage 與 GameUIManager；GameplayStage 協調 Area 設定及 StageFlowController 的關卡流程。

關卡中的 Goal 由 `GoalObject` 表示。存活的玩家接觸 Goal 後開始勝利演出：停止一般遊戲流程，播放角色動畫、相機運鏡及音效，並顯示勝利 UI。演出完成後按 Enter／手把 A 前往 Result；目前演出使用的動畫及相機、音效參數位於 `assets/settings/victory.json`。

玩家死亡後，世界照常更新並播放 Lucian 的死亡動畫、上升、粒子與淡出；演出結束後 StageFlowController 進入 GameOver、暫停戰鬥更新，顯示 GAME OVER 選單（上下選擇，Enter／手把 A 決定）。Retry 以目前的配置與讀取來源重新建立 GameScene，Title 返回標題；選單文字與版面位於 `assets/settings/game_ui.json` 的 `gameOver`。死亡優先於勝利，死亡演出期間不判定 Goal。

遊戲中按 P／Esc／手把 Menu 開啟暫停選單，選擇 Photo Mode、Options、Return to Game 或 Return to Title。暫停期間世界不繼續更新；Photo Mode 可移動相機並以 H／手把 Y 切換 HUD。Options 包含相機、音量及陰影品質設定，本機偏好儲存在執行檔旁的 `config/player_preferences.json`。選單操作可使用方向鍵／WASD、Enter 與手把方向鍵／A；Q／E 或 LB／RB 切換設定頁，R／Y 重設項目，T／X 重設頁面。

## 素材位置

Visual Studio 啟動時，專案設定以 `SSS_ASSET_ROOT=$(ProjectDir)assets` 指定素材根目錄。Debug 與 Release 都直接讀專案的 `assets`，新增或修改素材後不需要先複製到輸出目錄。

未指定 `SSS_ASSET_ROOT` 時，程式讀取執行檔旁的 `assets`。建置後的 `CopyAssets` 自動複製完整素材目錄並保留子資料夾；發布時將輸出目錄的遊戲 exe、`GameInputRawInputProxy.exe`、DLL、`shader` 與 `assets` 一起帶走。

模型、貼圖、動畫、音效、字型與 JSON 資料檔都共用 `AssetPath::Resolve()`（`Source/File/AssetPath.*`）。`SSS_ASSET_ROOT` 必須是絕對路徑；Shader 的 `.cso` 與 `config`（本機偏好與開發工具狀態）仍以執行檔位置為基準；遊戲調整值放在 `assets/settings`，跟著素材根目錄，所有解析都不依賴目前工作目錄。

## 資料檔與調整值

設計上會調整的數值只寫在 JSON 資料檔；C++ 只負責規則、驗證與套用（規則見 AGENTS.md「資料檔與調整值」）。struct 的成員預設值是中性值（0、false 或「功能關閉」），不是調整值。

| 檔案 | 內容 | 讀取 |
|---|---|---|
| `assets/stage/*.json` | 關卡配置、每個 Area 的相機／光源／移動 profile | `SceneDefinitionLoader` |
| `assets/settings/rendering.json` | 陰影（`shadow`）、Tone Mapping（`toneMapping`）、各物件類型的外框（`outline`）、Lucian 以外模型的近距離淡出（`defaultAlphaDither`）、Lucian 的 Face SDF、臉部外部投影與距離淡出（`lucian`） | `RenderingSettingsLoader`（Debug 可儲存） |
| `assets/settings/gameplay_camera.json` | 跨關卡共用的命中晃動（`hitShake`）與遮擋淡化（`occlusion`） | `GameplayCameraSettingsLoader` |
| `assets/settings/lucian.json` | 最大體力、重力、Foot IK、裙布與腿部碰撞、劍的握持／背負位置、無人機追隨與射擊、鎖定選敵與構圖、所有動作設定（含各動作的 `playback`：播放速度、播放範圍、事件位置） | `LucianDataLoader::LoadCharacter` |
| `assets/settings/lucian_animations.json` | 18 個動畫狀態的素材本身的性質：檔案、循環、預設混合時間、Foot IK、朝向修正 | `LucianDataLoader::LoadAnimationDefinitions` |
| `assets/settings/lucian_animation_transitions.json` | 各動畫組合的轉場覆寫（未登記的組合使用動畫定義的混合時間） | `LucianAnimationTransitions`（Debug 可儲存） |
| `assets/settings/enemy_robot.json` | 最大體力、重力、判定圓柱、受擊閃爍、各動作的偵測距離與速度 | `EnemyRobotDataLoader::LoadCharacter` |
| `assets/settings/enemy_robot_animations.json` | 7 個動畫狀態的素材、播放與事件位置 | `EnemyRobotDataLoader::LoadAnimations` |
| `assets/settings/particles.json` | 粒子層（貼圖、atlas、速度、壽命、顏色等）與由層組成的命名效果 | `ParticleEffectPresets::Load` |
| `assets/settings/ground_indicator.json` | 著地點表示的貼圖、大小、顏色、淡入淡出與二段跳圓圈 | `PlayerGroundIndicator` |
| `assets/settings/sword_trails.json` | 劍攻擊的軌跡（Ribbon）：依攻擊強度 Light／Medium／Heavy 的貼圖、混合、顏色、壽命、補點與斷開距離；在 `HitboxOn`～`HitboxOff` 期間記錄刀身兩點 | `LucianSwordTrailLoader` |
| `assets/settings/scene_flow.json`、`assets/settings/victory.json` | Title／Result／Loading 素材與勝利演出設定 | `SceneFlowLoader`、`VictorySettingsLoader` |
| `assets/settings/pause_menu.json`、`config/player_preferences.json` | 暫停選單版面與本機玩家偏好 | `PauseMenuDataLoader`、`PlayerPreferences` |
| `config/debug.json`（執行檔旁） | Debug 的效能顯示與 ImGui 視窗配置 | `DebugManager`（僅 Debug） |

格式：
- 最上層放 `formatVersion`，版本依資料檔格式而定；例如目前 `lucian.json` 為 7、`lucian_animations.json` 為 2。鍵名使用 camelCase。
- 多個項目共用相同值時，`actionDefaults`／`defaults`／`layerDefaults` 必須列出全部鍵，各項目只寫差異。例如 Lucian 的 `actions.Walk` 只寫 `startSpeed` 等與 `actionDefaults` 不同的值；`attack` 也可以只寫要改的鍵。
- 列舉以字串表示，例如 `"strength": "Heavy"`、`"velocityDistribution": "Sphere"`；向量與顏色以陣列表示。
- Lucian 動作事件放在 `assets/settings/lucian.json` 的各動作 `events`，以事件名稱、階段與時點定義；可使用例如 `atClipRatio` 的播放進度位置。實際欄位與時點以資料檔及讀取驗證為準。

讀取失敗時：
- 角色與粒子資料：缺檔、未知鍵（防止打錯字）、缺少必要鍵或數值超出範圍時，回報含檔名與鍵位置的錯誤（例如 `assets/settings/lucian.json.actions.Walk.maxSpeed: expected a number.`），該物件不建立，原檔保留。
- `rendering.json`：讀取失敗時陰影保持關閉、Tone Mapping 關閉（HDR 直接截到 0～1）、Lucian 使用中性外觀，錯誤輸出到 Debug 輸出；Debug 的儲存不會覆寫無法讀取的原檔。
- 修改資料檔後重新載入關卡或重新啟動即可生效，不需要重新編譯。

Debug 的「Reload saved shadow settings」與「Reload saved effects」以重新讀取資料檔取代原本回到程式預設值的按鈕。從 Visual Studio 啟動時 `SSS_ASSET_ROOT` 指向專案的 `assets`，Debug 的儲存直接寫入專案資料檔；直接執行輸出資料夾的 exe 時會寫入輸出資料夾內的副本，下次建置的 `CopyAssets` 可能以專案的檔案覆蓋它。

留在程式碼的數值：CPU／Shader 布局、物理求解與裙布模擬的 epsilon／固定步長／迭代次數、模型單位換算（劍 0.01、敵人 0.0067）、模型朝向修正、節點與網格名稱、模型與 Shader 路徑，以及著地點貼圖的圖形繪製參數。關卡相機／光源／移動 profile 在關卡 JSON 省略鍵時使用的值（`AreaCameraSettings`、`CameraArmSettings`、`SceneLightingSettings`、`AreaMovementSettings` 等的成員預設值）以及 Debug 自由相機的速度也暫時留在程式碼，是否改由資料提供尚待決定。

## 輸入與場景物件

CameraManager 持有相機與控制器，控制器使用 `unique_ptr<CameraControllerBase>` 交接所有權。
CameraManager 以 weak_ptr 觀察玩家，切換場景時重設相機與控制器；物件移除後停止追蹤，不延長玩家壽命。
Game 在物件、碰撞與粒子更新後呼叫一次 CameraManager::Update。沒有控制器的場景保持固定相機。
GameScene 預設使用第三人稱 GameplayCameraController。Debug 版的 F1 切換關卡編輯模式（見「F3 關卡編輯（Debug）」的 F1 編輯模式），進入時暫存目前相機與控制器並改用 FreeCameraController 的編輯相機，離開時還原視點；勝利演出或 Photo Mode 中不能進入。編輯相機與 Photo Mode 共用操作：WASD 水平移動、Q/E 升降，按住滑鼠右鍵拖曳或使用 IJKL 旋轉；手把使用左搖桿移動、LT/RT 升降、右搖桿旋轉。按住右鍵期間隱藏並限制游標。Release 沒有 F1 編輯模式，但遊戲暫停選單仍提供 Photo Mode。
Debug 版 F3 的 **Runtime Camera** 視窗顯示目前相機的位置、注視點、FOV 與裁切面，並可在 **Editor camera (F1)** 區塊調整編輯相機的位置、角度、水平／垂直移動速度、感度與角度限制。Area 使用的相機 Profile（FOV、yaw／pitch、輸入模式與速度／反轉、注視點偏移，以及 Arm 的長度／支點與鏡頭偏移／跟隨速度／碰撞留白／回復速度）要在 Scene Contents 選取後於 Inspector 編輯。
相機由 CameraManager 持有；Controller 讀取角色位置與輸入，CameraArm 計算端點，Controller 決定注視點並寫入 Camera。TargetOffset 是世界座標支點偏移；SocketOffset 是 yaw 基準的局部偏移（Y 維持世界上方），與 LookAtOffset 的世界座標注視點偏移分開。
Arm 分開保存未受碰撞修正的跟隨位置與實際端點，碰撞時立即回縮，解除後按秒平滑回復；目前使用既有 Stage 線段查詢。跟隨／回復速度單位為秒^-1，0 表示停用平滑。這些相機設定屬於 Area 的相機 Profile，存在關卡 JSON 的 `camera.profiles`，由 Area 選用；Debug 版可在 Inspector 編輯並保存，自由相機的設定不存檔。
`gameplay_camera.json` 的命中晃動和遮擋淡化一起驗證、套用。啟動時讀取失敗會停用這兩項效果。Debug 的 Runtime Camera 可重新讀取，失敗時保留上次有效值。
關卡物件的 `cameraInteraction` 分別指定相機避障、遮住玩家時淡化、近距離淡化及遠距離淡化；近遠距離可沿用共通設定或個別覆寫。Debug 的 Scene Editor 可在物件 Inspector 編輯並保存。遮擋淡化只用於遊戲相機，以玩家碰撞 Capsule 的兩端與中央進行查詢，陰影維持原樣；淡化程度與速度位於 `assets/settings/gameplay_camera.json` 的 `occlusion`。關卡使用格式版本 2。共通遠距淡化區間位於 `rendering.json` 的 `defaultAlphaDither`。鏡頭查詢使用地形的 Stage Collider、角色的 Body Collider，以及無人機子彈明確指定的球體。觸發區和追蹤目標本身不參與查詢。劍與無人機是主角的附屬物，距離淡化直接使用主角目前的設定（`lucian.alphaDither` 與場景中主角的 `cameraInteraction`），不另有個別設定，也不參與相機避障或遮擋查詢；無人機射出的 `DroneProjectile` 由 `lucian.json` 的 `drone.shooting.cameraInteraction` 設定；其他一般子彈與粒子使用各自的繪製方式，不參與這項場景物件設定。
Photo Mode 的相機另可用第一個標準手把的左搖桿移動、右搖桿旋轉、LT/RT 升降（依其設定的手把開關）。預設移動速度為每秒 6 單位。
滑鼠差值不乘 deltaTime；鍵盤及手把速度按秒計算。F1 編輯模式停用角色操作；預設暫停世界更新，開啟 Simulate world 後角色落下與接地等世界更新才會繼續。

InputManager 使用官方 `Microsoft.GameInput` **4.0.306／v4 API**，每幀輪詢。
鍵盤與滑鼠各建立一個 aggregate device，合併同種類裝置；控制器則各自保存輸入狀態。
`IsKeyDown/Pressed/Released`、`IsMouseButtonDown/Pressed/Released` 提供按住／本幀按下／本幀放開。
`GetMouse()` 提供移動與滾輪差值；`GetControllers()` 提供標準手把的按鈕、類比搖桿與扳機。
裝置插拔通知會先排入佇列，下一次 Update 才更動清單。回傳的狀態參照只供目前這一幀使用。
失去前景或顯示關閉確認時清空輸入，回到前景時不把原本按住的鍵當成新按下。F3／F11 也讀取同一套輸入。
每幀輪詢可能漏掉兩幀間完整完成的極短按下／放開；目前沒有另建輸入事件歷史或動作映射系統。

`SceneManager::ChangeScene(SceneName)` 或 `ChangeScene(std::make_unique<YourScene>())` 於下一幀開始套用，避免在物件回呼中銷毀正在使用的 SceneBase。
啟動進入 `TitleScene`：P／手把 Menu 開始遊戲，Esc 要求結束遊戲。Debug 版鍵盤上排的 **0** 每次按下，依 `TITLE → GAME → RESULT → TITLE` 循環；長按不連續切換。
此快捷鍵只在 Debug 提供，由 Game 讀取 InputActions 操作訊號，SceneManager 建立新的具體場景，下一幀開始時安全套用。
GameScene 依關卡 JSON 建立地形、Lucian、敵人與 Goal。勝利演出完成後確認進入 Result；Result 顯示背景，按 P／Esc／手把 Menu 返回 Title。
場景透過 `Game::GetObjectManager().Add(std::shared_ptr<ObjectBase>)` 登錄已初始化的物件，新物件於下一幀開始加入。ObjectManager 強持有物件；需要長期觀察的對象使用 weak_ptr，Collider 值資料與物件 ID 查找維持原樣。
`Remove(object)` 先標記並停用物件，更新／碰撞或繪製走訪結束後才釋放；重複要求移除不會重複刪除。
物件死亡、場景切換後，先前取得的物件指標不可再使用。

物件透過 `GetColliders()` 持有及更新世界座標形狀；CollisionSystem 每幀建立快照，跳過停用 Collider、停用物件及同一物件內的碰撞體。
發生重疊時呼叫物件的 `OnCollision`，預設每幀通知。物件在通知中要求移除或停用後，當幀不再收到後續通知。
`Overlap(collider, ignored)` 回傳重疊物件，對同一物件去重；判定不會自動推擠、套用重力或扣血。

## 關卡 JSON 與 Area

GameScene 的世界由 `assets/stage/v2_test.json`（`formatVersion` 2）配置，Debug 與 Release 讀取同一份：

- `objects`：物件的 `id`、`type`（StageGround／StagePlatform／StageRamp／StageCylinder／Lucian／EnemyRobot／EnemyRobotRanged／Goal）、`active`、`transform`（position／rotationDegrees／scale）、`properties`（尺寸與形狀參數），以及可省略的 `appearance`（只有 `tint`；外框改存 `rendering.json`，寫了 `appearance.outline` 的關卡會驗證失敗）。`playerId` 指定玩家。
- `camera`：初始相機位置與注視點、近遠裁切面，以及 `defaultProfileId` 與 `profiles`（FOV、yaw／pitch、輸入模式、Arm 與跟隨參數）。
- `lighting`：`defaultProfileId` 與 `profiles`（directional 光源與 Toon 設定）。
- `stageAreas`：Area 的 `id`、`bounds`、`priority`、`cameraProfileId`、`lightingProfileId` 與 `movementSettings`（Free3D／SideAxis／TopDown2D／Rail）；不在任何 Area 內時使用 `defaultMovementSettings` 與預設 Profile。

StageAreaController 依玩家位置選出範圍內優先順位最高的 Area（同優先順位取定義較後者），Area 沒有指定 Profile 時使用預設 Profile；選擇改變時才套用相機、光源與移動設定。
SceneDefinitionLoader 載入並驗證；驗證失敗時不載入該場景、回報錯誤並保留原檔。SceneDefinitionApplier 依配置建立地形、玩家、敵人及 Goal 並登錄到 ObjectManager。Writer、SceneEditor 與 ImGui 面板只在 Debug 編譯，Release 只讀取已儲存的配置。

## 碰撞形狀與範圍

保留原專案的 Segment、Plane、Sphere、Capsule、直立 Cylinder、AABB、OBB，並把原本另外處理的 Ramp 和地面 Quad 納入同一個 Collider 入口。
`SetAABB`、`SetOBB`、`SetRamp` 建立世界座標形狀；角度沿用原專案的弧度。

支援的配對（反向順序同樣支援）：

| 形狀 | 對應形狀 |
|---|---|
| Segment | Plane、Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Plane | Sphere、Capsule、AABB、OBB |
| Sphere | Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Capsule | Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Cylinder | Cylinder |
| AABB | AABB |
| OBB | OBB |

形狀種類全部保留，但原專案沒有提供任意兩種形狀之間的完整矩陣，例如 Cylinder–OBB、AABB–OBB、Ramp–Ramp 仍未實作。
可用 `IsCollisionSupported` 區別未支援配對；未支援配對的 `CheckCollision` 回傳 false。
Capsule–盒體／Cylinder 與 Sweep 沿用原專案的近似算法，不是完整剛體物理或精確連續碰撞系統。

## 已接入功能

- 啟動為 **1280×720 視窗**；F11 切換 **1920×1080 無邊框模式**，再按返回原位置。
- 兩種模式皆為 16:9；禁止拉伸及最大化，DPI 改變時仍維持指定的客戶區像素大小。
- 無邊框模式定位到目前螢幕左上角。本階段固定為 1920×1080，適用目前的 1080p 螢幕；不自動改成其他螢幕解析度。
- back buffer 與客戶區大小相同；內部渲染解析度獨立設定尚未加入。
- 停用遊戲視窗的 IME，並停用 ImGui 的 IME 回呼；目前沒有文字輸入元件。
- 關閉視窗或 Alt+F4 顯示確認對話，預設選擇「否」，取消後繼續遊戲。
- （Debug）F3 工具視窗預設顯示，**F3** 切換；**Performance (F3)** 視窗提供：FPS、幀時間、CPU 更新／繪製時間、Present／垂直同步時間、解析度及實際 GPU 名稱。
- FPS 每 0.5 秒更新；其餘顯示上一幀數值。CPU render 包含 ImGui 提交，Present 另計；這些不是 GPU 執行時間。
- 高性能順序選取支援 DX11 的硬體 GPU，並加入 NVIDIA／AMD 提示匯出。可在效能面板確認實際裝置。
- （Debug）ImGui Win32／DX11 backend 已接上初始化、每幀更新、Windows 訊息、繪製及關閉流程。
- （Debug）F3 工具可拖曳標題／分頁停靠、合併分頁或在遊戲視窗內浮動；上方 Windows 選單可重開面板或 Reset layout。預設左側為關卡編輯，右側為角色／渲染設定，下方為執行狀態。中央保留遊戲畫面，遊戲仍使用整個主視窗繪製。
- 版面及面板開關使用 ImGui 原生設定，存入執行檔旁的 `config/debug.json`，與關卡 JSON 分開。F3 隱藏時保留停靠關係；F11／視窗尺寸變更時調整停靠區並將超出邊界的浮動面板移回畫面。未啟用獨立 OS 工具視窗。
- nlohmann JSON 已接上實際讀寫：F3 工具的顯示狀態與版面（Debug）儲存在 **執行檔旁的 `config/debug.json`**，不受工作目錄影響。

首次正常結束會建立設定檔，例如：

```json
{
    "visible": true,
    "toolLayoutVersion": 2,
    "toolLayout": "（ImGui 版面設定文字）",
    "toolWindows": {
        "Performance (F3)": true
    }
}
```

設定格式錯誤時採用預設值，保留原檔；舊版的 `showPerformance` 鍵仍可讀取；存檔失敗會送出偵錯訊息。
其他程式碼可直接呼叫 `JsonFile::Load(path)`／`JsonFile::Save(path, value)`；失敗以例外通知呼叫者。

## 第三方程式碼與註解

完整的命名、常數、智慧指標、類別、排版、架構、錯誤處理及 Shader 規範集中在 [AGENTS.md 的「V2 自製程式碼規範」](AGENTS.md#v2-自製程式碼規範)，包含已確認保留的例外。
編輯器的縮排、換行及編碼設定放在根目錄 [.editorconfig](.editorconfig)。

ImGui 使用官方 `v1.91.0-docking`，Win32／DX11 backend 與核心保持同版；nlohmann JSON 維持 3.11.3。來源放在 `third_party`，不依賴原專案路徑。
自製 `.cpp`／`.h` 註解皆使用日文，檔案為 UTF-8 BOM、CRLF。
所有自製程式碼（含測試及遷移進來的程式碼）一律使用四個空白縮排，禁止使用 Tab 縮排；第三方庫維持原有格式。
第三方原有註解及授權保持保留。碰撞幾何需要的 DirectXTK SimpleMath 檔案放在 `third_party/DirectXTK`；僅替換 SimpleMath.cpp 的 Toolkit PCH 引入，以便獨立編譯，不引入整套 Toolkit。

GameInput 版本記錄在 `packages.config`，套件位於 `nuget_packages/Microsoft.GameInput.4.0.306`，由官方 NuGet targets 設定 include 與 library。
來源：[Microsoft GameInput 套件](https://www.nuget.org/packages/Microsoft.GameInput/4.0.306)、[微軟輸入 API 概要](https://learn.microsoft.com/ja-jp/gaming/gdk/docs/features/common/input/overviews/input-overview?view=gdk-2604)、[DirectXTK SimpleMath](https://github.com/microsoft/DirectXTK)。
在套件未還原的電腦，先使用 Visual Studio 的 NuGet 套件還原。
建置時會將 x64 版 `GameInputRedist.dll` 與 `GameInputRawInputProxy.exe` 複製到執行檔旁，供未安裝 GameInput Runtime 的電腦使用。發佈時請一併帶走。也可使用官方套件內的 `redist/GameInputRedist.msi` 安裝 Runtime；實際輸入與焦點行為仍需在目標電腦確認。

## Assimp

沿用原專案使用的 Assimp **5.2.5**，標頭、x64 Debug／Release import library 及 DLL 放在 `third_party/assimp/5.2.5`。
專案以相對路徑設定 include 與 library；Debug 連結 `assimp-vc143-mtd.lib`，Release 連結 `assimp-vc143-mt.lib`。
建置後 `CopyAssimpRuntime` 將對應 DLL 複製到執行檔旁，不依賴本機 `C:\assimp` 安裝位置。
Visual Studio 的 `third_party\assimp` filter 收納標頭、函式庫、DLL 與授權檔。

可直接 `#include <assimp/Importer.hpp>`，以 `Assimp::Importer::ReadFile()` 匯入模型；回傳的 `aiScene` 由 Importer 持有，Importer 銷毀或重新讀檔後不可繼續使用。
V2 的 `AssimpModelLoader`／`AssimpConverter` 已處理靜態模型與材質／貼圖轉換，`StaticModel` 負責 GPU 上傳及繪製。骨骼模型與動畫播放已接入。
來源與授權：[Assimp 5.2.5](https://github.com/assimp/assimp/tree/v5.2.5)、[LICENSE](https://github.com/assimp/assimp/blob/v5.2.5/LICENSE)。

## 仍未移植

Alt+Enter 獨占全螢幕、自訂 CPU 限幀／timeBeginPeriod、IME 開關、舊遊戲場景／素材、DirectXTK 的渲染／音效等其他功能與舊模型載入封裝。
main 的主控台 UTF-8 設定、CRT 記憶體報告及集中引入標頭也未加入。

## 建置與檢查

用 Visual Studio 2022 17.13 以上或 Visual Studio 2026 開啟 `2026-DX11-3D-SSSV2.slnx`，選擇 Debug／x64。Visual Studio 2026 也需要安裝 v143 工具集。
輸出位於 `bin/x64/Debug/2026-DX11-3D-SSSV2.exe`。
Release／x64 是純遊戲版，輸出位於 `bin/x64/Release/`，不編譯 Editor、ImGui 與其他開發工具；Debug／Release 的分界規則見 AGENTS.md。

## 模型的每物件外觀

StaticModel 與 SkinnedModel 都使用 `Draw(world, instanceOverride, textureOverrides)`；第三個引數可以省略，Shader 仍由呼叫端設定。模型幾何與預設材質維持共用，每個物件可另行指定貼圖。

只有使用模型的物件持有 ModelAppearance，由 `GetModelAppearance().Parameters` 提供每個物件自己的 32-byte CPU 色彩資料：`Tint` 的 RGB 是 linear 色彩乘數，W 是 Alpha 乘數；`Flash` 的 RGB 是 linear 閃色，W 是 0～1 混合強度。預設 Tint=(1,1,1,1)、Flash=(1,0,0,0)，維持原外觀。

例如 `lucian.GetModelAppearance().Parameters.Flash = {1.0f, 0.0f, 0.0f, 1.0f};` 只讓該角色呈現紅色；設 `Flash.w = 0.0f` 取消閃色。受擊時間由遊戲邏輯控制，此次只建立外觀參數入口。透明混合仍依原有 RenderLayer 設定；改 Tint.w 不會自動切換繪製層。

Renderer 在每次模型繪製前更新同一個 32-byte PS b3 常數緩衝，不為每個物件建立材質清單或 GPU 覆寫緩衝。兩個模型 PS 使用 InstanceOverride.hlsli，在 linear 空間套用覆寫、再轉回 sRGB；骨骼模型的透明像素裁切會使用覆寫後的 Alpha。

每物件貼圖由 `GetModelAppearance().SetTextureOverride(materialIndex, texture)` 設定，編號從 0 開始，對應模型的材質編號。StaticModel、SkinnedModel 與目前的模型物件都已接入此流程。貼圖需使用符合該模型 UV 的圖片，可透過 ResourceManager::LoadTexture 取得共用的 Texture。

```cpp
// 兩個物件共用同一模型，分別使用已載入的貼圖。
captain.GetModelAppearance().SetTextureOverride(0, captainTexture);
soldier.GetModelAppearance().SetTextureOverride(0, soldierTexture);

// 清除此材質的設定，恢復模型的預設貼圖。
captain.GetModelAppearance().SetTextureOverride(0, nullptr);
```

未指定的材質、空槽及未載入的覆寫貼圖都沿用預設貼圖。ModelMaterial 在繪製時選擇貼圖並更新 TextureEnable，使用局部材質參數，不修改共用材質。此功能目前覆寫 Diffuse／基礎色貼圖，可與 Tint、Flash 同時使用；不建立每物件材質副本。

2026-10-10：模型權責 review 修正。ObjectBase 不再提供模型外觀入口；LucianCharacter、TestModelObj 與 StageTerrainBase 各自持有 ModelAppearance，Sprite／文字保留原本的外觀介面。ResourceManager 的靜態／骨骼模型快取與回傳型別改為 shared_ptr<const Model>，使用端只能查詢與繪製。

靜態／骨骼匯入共用 AssimpConverter 的貼圖路徑解析：相對路徑保留子資料夾，絕對路徑優先使用模型資料夾內的同名圖片，再嘗試原位置；未找到指定子資料夾時才嘗試同名圖片。骨骼模型的圖片參照／解碼／GPU 圖片建立失敗會保留模型與材質色，透過 GetWarnings() 回報；模型幾何或骨架錯誤仍屬載入失敗。

2026-10-11：動畫／資源 review 後續修正。動畫通道沒有 rotation key 時，保留骨架原始 Local 的旋轉；位置與縮放仍各自取樣。

骨骼上限移至 SkinningConstants：shader/SkinningConstants.hlsli 唯一定義 128，Source/Graphics/Animation/SkinningConstants.h 提供 C++ 的 SkinningConstants::kMaxBones；匯入器、Animator、SkinningPalette 與 HLSL 共用。SkinningPalette 以 static_assert 檢查矩陣大小、16-byte 對齊及 DX11 常數緩衝容量。

Texture::SetGpu、Shader::SetGpu 與 SkinningPalette::Bind 原本就可由 const 物件呼叫，綁定只修改 GPU context。ResourceManager 的貼圖／Shader 快取、回傳值及使用端改為 shared_ptr<const T>；Create／Load 仍在完成載入前使用可修改的物件，每物件外觀仍由物件自身持有。

## Lucian 動畫控制器

LucianCharacter 持有自己的 LucianAnimationController；控制器持有 Animator 和唯讀 clip 引用，SkinningPalette 仍由角色在 Draw 上傳最終骨骼矩陣。共用 Animator 負責時間、取樣與混合，不依賴 Lucian 狀態或 GPU。

角色各自持有的 `LucianAnimationDefinitionSet`（結構在 `Source/Object/Character/Lucian/Animation/LucianAnimationDefinition.h`，值在 `assets/settings/lucian_animations.json`）集中登記 18 個狀態的素材與循環。播放速度由動作的 `playback` 決定：Walk 與 Jog 共用 Jog clip，各自以 0.6／1.2 倍速播放；其餘狀態的播放速度以 `assets/settings/lucian.json` 為準。控制器實際使用的新增 FBX 從 V1 複製，來源專案未修改，建置會複製到輸出資料夾。

```cpp
using State = LucianAnimationController::State;
auto& animation = lucian.GetAnimationController();
animation.TransitionTo(State::Run);                // 預設混合 0.15 秒。
animation.TransitionTo(State::AttackA, 0.1f);       // 可指定混合時間。
animation.PlayAnimationImmediately(State::AttackA); // 立即從頭播放。
```

控制器初始化後播放 Idle；相同狀態的 TransitionTo 不重設進度，單次動畫結束後停在最後姿勢，由角色行動邏輯決定下一個狀態。GetAnimationState／GetClipRatio 在混合中代表切換目標，IsFinished 要等非循環動畫與混合都結束。Animator 會讓混合來源繼續播放；混合被打斷時從當下顯示的姿勢重新混合，避免跳回舊動畫姿勢。

動畫清單、播放設定、切換／混合與查詢已完成；移動、跳躍、攻擊與 Foot IK 的使用端見下方。轉場設定與編輯見「Lucian 動畫轉場編輯器」，動畫事件見「Lucian 動作與動畫事件分工」。RunTurn180 使用 Root Motion；動作事件也可觸發音效與粒子。

## 輸入操作層

Game 每幀依序呼叫 InputManager::Update()、InputActions::Update(*inputManager)，再更新場景、物件與相機。InputManager 只讀取硬體；InputActions 集中預設對應，公開同一幀的訊號；利用側決定遊戲中的反應。查詢不消耗訊號。

### 已確認的鍵盤／滑鼠操作

| InputAction | 預設對應 | 使用方式 |
| --- | --- | --- |
| Move | WASD；第一支標準手把左搖桿 | GetValue，x/z 為右／前；斜向長度最多 1 |
| Walk | 左／右 Ctrl | IsDown；配合 Move 決定慢走 |
| Dash | 左／右 Shift；第一支標準手把 RT，閾值 0.5 | IsPressed 觸發前／後閃避；持續 IsDown 則在閃避結束後跑步 |
| Jump | Space | IsPressed 支援跳躍／二段跳；IsDown 預留給空中抓 Pod |
| PodRelease | 滑鼠左鍵／右鍵 | 僅提供輸入訊號；目前沒有使用端 |
| PodFireToggle | Tab | IsPressed；Pod 自己持有持續射擊開／關狀態 |
| CameraLook | IJKL；第一支標準手把右搖桿 | GetValue，x/y 為右／上；各軸限制在 -1 到 1 |
| MouseLookDelta | 滑鼠移動 | GetValue，單幀 x/y 距離為右／上 |
| Interact | F | IsPressed；互動效果尚未實作 |
| LightAttack | H／滑鼠左鍵 | IsPressed／IsDown；連段與長按判定由角色處理 |
| HeavyAttack | U／滑鼠右鍵 | IsPressed 觸發地面／空中重攻擊；蓄力尚未實作 |
| LockOn | Q | 提供 IsPressed／IsDown，由鎖定系統決定行為 |
| LockTargetLookPrevious／LockTargetLookNext | J／L | 3D 鎖定時按下切換目標 |
| Special1 | E | IsPressed；必殺技尚未實作 |
| PodProgram | R | IsPressed；子機必殺技尚未實作 |
| CameraReset | C／滑鼠中鍵 | IsPressed |
| SelfDestruct | B | IsDown／IsReleased；長按時間由角色管理 |
| Pause | P／Esc | IsPressed；系統選單開／關由遊戲處理 |
| UseItem | 1／手把十字鍵上 | 恢復道具，僅準備輸入訊號 |
| ToggleLight | 2／手把十字鍵下 | 手電筒，僅準備輸入訊號 |
| ItemSlotLeft／ItemSlotRight | 3／4，手把十字鍵左／右 | 功能未決定，僅準備輸入訊號 |

自動向前跑、裝備切換、Pod 切換、Del 快捷選單、撫摸 Pod 不加入。2D 子機方向使用 IJKL 或手把右搖桿；手把的 RB 組合鍵提供必殺與自爆的預留輸入。

### 開發操作與 F1 編輯模式（僅 Debug）

| InputAction | 操作對應 | 利用側 |
| --- | --- | --- |
| ToggleEditorMode | F1：切換關卡編輯模式；ImGui 使用鍵盤時不接收 | Game（SceneEditor／CameraManager） |
| EditorSelect | 滑鼠左鍵：Select 選取／Place 放置／Move 確定位置 | ScenePlacementTool |
| TogglePerformance | F3 | Game |
| ToggleGizmos | F2：切換 Gizmos 整體顯示／隱藏；各類別由 F3 的 Gizmos 面板選擇 | Game／DebugManager |
| NextScene | 0 | Game |

以下相機操作 Release 也保留，供 Photo Mode 與 Debug 編輯相機使用：

| InputAction | 操作對應 | 利用側 |
| --- | --- | --- |
| CameraMove | WASD、Q/E；第一支標準手把左搖桿／扳機 | FreeCameraController |
| CameraLookDrag／CameraLookDelta | 按住滑鼠右鍵／按住時的滑鼠移動 | Game、ScenePlacementTool／FreeCameraController |

Photo Mode 與 F1 編輯相機都讀取 CameraLook，因此 IJKL／手把右搖桿可旋轉；編輯模式中的左鍵（含 Ctrl＋左鍵）是 EditorSelect，不旋轉相機。CameraMove 的 x／y／z 是右／上／前。CameraLookDelta 使用右鍵拖曳，MouseLookDelta 供正常遊戲攝影機使用；兩種單幀距離都不乘 deltaTime。CameraLook 的方向量由相機乘感度與 deltaTime。GetValue(action, false) 可排除手把，保留 SetGamepadEnabled 的行為。

按鈕的 Down／Pressed／Released 先合併同操作的別名鍵與裝置再判定，避免 H／左鍵、C／中鍵、Shift／RT 持續按住時換來源造成第二次 Pressed。InputManager 保存前一幀 Gamepad 完整狀態，RT 與按鈕使用相同的焦點復歸基準。多支手把仍只使用第一支標準 Gamepad，搖桿沿用 0.15 死區。

Shift＋Space 只提供 Dash 與 Jump 訊號；Pod 推進跳躍已排除。空中抓住 Pod 時，放開跳躍鍵會放手；PodRelease 目前沒有使用端。輸入層不管理動畫、射擊切換狀態、長按計時、暫停或角色／自由相機的控制權。

```cpp
if (const std::shared_ptr<InputActions> input = InputActions::GetInstance())
{
    const DirectX::SimpleMath::Vector3 move = input->GetValue(InputAction::Move);
    const bool isWalking = input->IsDown(InputAction::Walk);
    // 利用側で move と isWalking を使う。
}
```

操作訊號與預設綁定已集中於 InputActions；角色移動、跳躍／二段跳、閃避、A／B／C 連段、重攻擊、第三人稱相機與 C／中鍵回正已接入，F1 編輯模式切換只在 Debug 提供。無人機持續射擊已接入；3D 移動模式可鎖定及切換目標。Program 射擊、Pod 抓取、一般互動與自爆仍未完成。綁定仍集中寫在 InputActions.cpp，尚未加入遊戲內改鍵或 INI 綁定載入／儲存。Windows 視窗、焦點與全螢幕操作仍由 Application 管理。

## INI 讀取工具

IniFile 與 JsonFile 同樣是檔案函式，不是 Manager；不持有輸入、音量或相機設定。提供 ReadString、ReadInt、ReadFloat、ReadBool，接收檔案路徑、區段、鍵名與預設值，目前沒有寫入功能，也尚未接入遊戲設定。

```cpp
const auto forward = IniFile::ReadString(path, L"Bindings", L"CameraForward", L"W");
const float sensitivity = IniFile::ReadFloat(path, L"Camera", L"Sensitivity", 0.005f);
const int volume = IniFile::ReadInt(path, L"Audio", L"Volume", 100);
const bool enabled = IniFile::ReadBool(path, L"Audio", L"Enabled", true);
```

Windows 內建 INI API 使用 ASCII 或 UTF-16LE 檔案；中文文字使用含 BOM 的 UTF-16LE，不把含非 ASCII 文字的 UTF-8 檔案當成支援格式。ReadString 回傳 std::wstring；區段與鍵名不區分大小寫。相對路徑先依目前工作目錄轉成絕對路徑，避免 Win32 改去 Windows 目錄尋找；遊戲使用端應傳入以執行檔位置解析的設定完整路徑。

缺少檔案／區段／鍵時回傳預設值；存在但為空的字串仍回傳空字串。整數是十進位；浮點數以 '.' 為小數點，接受科學記號，拒絕溢位、NaN、Infinity 及數字後多餘的字元。布林值接受 true/false、1/0、yes/no、on/off，不區分大小寫。非法數值／布林值回傳呼叫端預設值，不修改原檔。空路徑／區段／鍵會拋出 invalid_argument，路徑解析及配置失敗沿用標準庫例外。

## Lucian 劍與無人機模型

LucianCharacter 直接持有 LucianSword 與 LucianDrone。初始化時由兩個裝備類別透過 ResourceManager 載入自己的唯讀模型、Shader 與貼圖；GameScene 保持角色配置，不處理裝備資源。

每幀先更新動畫，再由 LucianCharacter 把角色位置、朝向與 Animator 的模型空間節點姿勢及戰鬥模式傳給裝備。Normal 把劍接到 Chest，Combat 接到 Hand.R；持劍位置只由模式決定。握持與背部偏移、0.01 模型縮放及背部平滑速度 8 都沿用 V1。

LucianCharacter 保存獨立的 `Mode::Normal`／`Mode::Combat`，透過 `GetMode()`／`IsCombatModeActive()` 查詢，`SetMode()` 切換並重設戰鬥待機計時。攻擊輸入先進入 Combat；走路、Jog、Run、跳躍和落地保留模式。接地且停下時，Normal 選擇 Idle，Combat 選擇 CombatIdle；連續停留在 CombatIdle 滿 3 秒回到 Normal。移動、空中、落地動畫與排他行動會清除這段待機計時，新的攻擊輸入也會重新計時。這段行為沿用 V1，模式與計時改由 V2 角色判斷，動畫控制器只負責播放。

無人機沿用 V1 的一般跟隨偏移 (1, 1, 0.5)、位置／旋轉平滑速度 5，按模型包圍尺寸正規化為直徑 0.4。M1Robot／M2Robot 明確使用同梱的兩張 BaseColor；繪製時以白色 Diffuse 顯示貼圖原色，保留共用模型的預設材質。

模型階段從 V1 複製實際使用的 6 個檔案：DroneSciFi 的 FBX 與兩張 BaseColor，以及 katana 的 FBX、katana.jpg、saya.jpg。建置會把素材複製到執行檔旁的原相對目錄。劍與無人機已接入下方的 V1 Toon Shader；Drone 的射擊與彈體仍待實作，劍的近戰判定見「Lucian 動作與動畫事件分工」。

## V1 Toon Shader

Lucian 本體使用 `SU_SkinningVS`，劍、無人機、StageGround／Platform／Ramp／Cylinder 使用 `SU_VS`；以上物件都使用 `SU_Toon_AlphaDitherPS`。保留 V1 原檔名，包括 `common.hlsl`；V1 現行 shader 目錄沒有名稱包含 sss 的檔案。移植維持 Half-Lambert、Body／Face Toon、Face SDF 的 R／G 光向選擇及 AlphaDither 算法，依 V2 調整 GPU slot、row_major 矩陣和骨骼上限。Tint／Flash 仍在 linear 色彩空間套用；V2 直接在 PS 把結果編碼成 sRGB，供現有 UNORM 畫面輸出。

每個 SceneBase 擁有 DirectionalLightSettings 與 ToonSettings，GameScene 的正式設定來自關卡 JSON `assets/stage/v2_test.json` 的 `lighting.profiles`，依 Area 切換。Game 在 3D 物件繪製前把設定傳給 Renderer；Renderer 管理共用的 Light／Toon／FaceSDF／AlphaDither GPU buffer。光源的既有 linear 值保持原值，Toon ShadowColor 由 sRGB 轉成 linear。

只新增 V1 實際使用的資料貼圖：`FaceSDF_UV.png`、`bayer_matrix.png`，全部採 Raw 取樣。AnimationLoader 標記 MAT_FaceSDF 並沿用 V1 的同名臉部 Mesh UV1 投影補完。臉部判定只看 MAT_FaceSDF 材質旗標：該材質套用 Face Toon（啟用 Face SDF 時改用 SDF 明暗），其餘材質套用 Body Toon；V1 的區域遮罩 `TEX_Body--mask_1face0body.png` 已不使用。Renderer::BindToonForDraw 綁定場景 Toon 設定並清除前一物件的 SDF；不改寫場景 Toon 設定，也不再由各物件複製／還原。Lucian 在綁定後從當前 Head 姿勢更新 SDF 軸，並傳入 Head 的世界位置。臉部的自身明暗只由 SDF 決定，不逐像素讀陰影圖；但其他物體投下的影子仍會反映到臉上：從 Head 往光源方向偏移 `faceShadowSampleOffset` 的一點查詢陰影圖（PCF，不套用 NdotL cutoff 與法線偏移），可見度乘在 SDF 明暗上再判斷亮暗，與身體的「Half-Lambert × 陰影可見度」相同。偏移量要讓取樣點落在頭髮外，避免被自己遮住；設定在 `rendering.json` 的 `lucian.faceCastShadowEnabled`／`faceShadowSampleOffset`，F3 的 Lucian effects 可調整。整張臉共用同一個可見度，影子邊界切過臉時不會出現半張臉的陰影。角色與劍維持 50～55 的遠距離漸隱；無人機與地形保留近距離漸隱並停用遠距離漸隱。

地形保留原有材質顏色、棋盤貼圖與碰撞，不再於初始化時把固定光向的明暗寫入頂點；面明暗改由場景光源與世界法線計算。UI 與 Billboard 保留原有 Sprite Shader。本段記錄 Toon 移植背景；目前已接入 Shadow Map、HDR、Tone Mapping、Bloom、Color Grading 與 FXAA，繪製順序見「程式流程」。法線控制的 Toon 明暗和臉部 SDF 已生效。

## 角色移動、接地與第三人稱相機

GameScene 預設第三人稱，Debug 的 F1 切換關卡編輯模式（編輯相機）／第三人稱；長按不重複切換。WASD／第一支標準手把左搖桿依相機水平視線移動，Ctrl 慢走，Shift／RT 按下觸發閃避，持續輸入則在閃避結束後跑步，Space 一般跳躍。最高速度沿用 V1 的慢走 3、Jog 6、Run 9；二段跳已實作，Pod 空中動作仍待實作。

Lucian 的速度參數當初參考 `DWsss/DWPlayableCharacterNormal.h`（參考來源會隨時間更替，不必逐項照抄）；動作設定的資料結構在 `Source/Object/Character/Lucian/Action/LucianActionSettings.h` 的 `LucianActionSettingsSet`，各動作的值寫在 `assets/settings/lucian.json` 的 `actions`（共通值在 `actionDefaults`）。Walk／Jog／Run 各自填寫 `StartSpeed`、`MaxSpeed`、`Acceleration`、`Deceleration`；AirIdle 的 `MaxSpeed` 是空中速度上限，`Acceleration`／`Deceleration` 仍是預留參數。速度單位為世界單位／秒，加減速為世界單位／秒²，不沿用 DWsss 的像素數值。執行中以 `GetActionSettings()` 取得設定副本，修改指定動作後交給 `SetActionSettings()`；無效值保留原設定。

地面最高速度為 Walk 3、Jog 6、Run 9，空中上限預設 9。走跑依各組 `MaxSpeed` 決定要求的水平速度；跳躍當幀與空中將選定速度限制在 `AirIdle.MaxSpeed` 以內。`StartSpeed`、`Acceleration`、`Deceleration` 仍保留為設定參數，這次不加入新的起步加速或放開後滑行行為。

角色自身的走跑、閃避、攻擊前進與 180 度轉身 Root Motion 平移，一律產生世界單位／秒的水平 Velocity，再由 CharacterMovementComponent 配合跳躍、重力與物理時間步整合位置及碰撞。攻擊保留動畫進度的累積距離曲線，以本次前後時間的距離差換算平均速度；轉身只換算 Root Motion 的平移，yaw 仍沿用原本角度。碰撞移除朝向牆內的速度，不補回受阻距離，動作停止或取消後不殘留水平速度。陡坡滑落也以速度進入同一套移動解算，滑坡速度不累積到重力速度；F3 顯示完整 XYZ Velocity。

初始化配置、外部傳送、特殊瞬間移動與編輯器重新定位可直接指定座標；一般動作的平移不得繞過 Movement。碰撞推出與接地貼合是移動解算內的位置修正，不會換算成角色的主動速度。

第三人稱使用普通滑鼠移動、IJKL／第一支標準手把右搖桿旋轉；C／中鍵回到角色背後。沿用 V1 ThirdPerson3D 的距離 5、FOV 50、上下角度 ±75 度與視角速度；加入平滑跟隨與地形遮擋縮短。追蹤對象以 weak_ptr 觀察，每幀確認物件 Id 仍在 ObjectManager 內，刪除後不保留懸空指標。Windows 游標限制與隱藏由 Application 處理，F1 進入編輯模式（之後只在按住右鍵時限制）、失焦、關閉確認及結束遊戲時解除。

角色基底持有自己的 CharacterMovementComponent；PlayableCharacterBase 只負責輸入開關與相機相對移動方向，Lucian 選擇速度、轉向與動畫。移動元件不依賴輸入、相機、動畫或 GPU；保存個別移動設定、Vector3 速度、斜坡滑落速度、接地與當幀結果。`GetVelocity()` 提供碰撞限制後的動作、重力與滑坡速度合計，`GetVerticalVelocity()` 保留跳躍／重力速度查詢。它使用 Transform 作為唯一持續座標來源，更新中的暫存解算位置在結束時寫回 Transform，再同步穩定 Id 的 Body Capsule。Capsule 依共用 SkinnedModel 的唯讀本地邊界產生。

CollisionSystem 從當前有效、非 Trigger、Stage 類別 Collider 產生地形形狀快照，並提供相機的最近線段命中查詢。沿用 V1 地面／OBB／圓柱／斜坡支持、水平滑牆、天花板、斜坡跟隨、重力 -24、跳躍速度 8.5、最大段差 0.1 與 65 度陡坡滑落；物理細分時間步。低段差在足先先接觸時允許單點支持，避免短時間步尚未取得三點支持就被側壁擋住；其他方盒／斜坡保留複數支持點。原有 Enter／Stay／Exit 通知與延後增刪順序維持。

Game 仍依序讀取硬體、轉換 InputActions、更新場景規則與物件、碰撞通知、再更新相機。自由相機停用角色的操作，角色重力、接地與動畫仍執行。當時尚未搬入 V1 場景戰鬥集中處理、全套相機 Profile、區域控制、動畫 JSON 編輯器或每角色材質複製；相機 Profile 與區域控制現由關卡 JSON 的 Area 提供，動畫 JSON 編輯器見「Lucian 動畫轉場編輯器」。

## Lucian 動作與預留入口

2026-10-11：本階段只加入介面、狀態與每幀呼叫位置。Pod 推進跳躍不做，已移除 `InputAction::PodJump`；空中抓住 Pod／放手仍保留。移動、走跑速度、一般跳躍與現有 16 個動畫素材維持原設定。

| 持有者 | 責任與現況 |
| --- | --- |
| LucianCharacter | ActionState 與 TryStartAction／UpdateActionState 的輸入分派。Run 專用 180 度轉身、前後閃避、A／B／C 連段與收招、重攻擊、二段跳已實作；重攻擊蓄力、Pod 抓取／保持／放手、自爆與死亡演出仍為預留 |
| LucianCharacter | TryInteract 尚未實作；鎖定及切換目標由 LucianLockOn 處理 |
| LucianSword | Attack、TryGetAttackCollider 已實作；角色在掛接更新後同步 Attack Collider，命中由 LucianCharacter 以 TakeHit 處理並對同一次播放去重 |
| LucianDrone | Fire、TryToggleContinuousFire、TryFireProgram 仍為預留；射擊開關、間隔與 Program 冷卻由 Pod 持有，發射物仍交給場景集合 |
| LucianAnimationController | ConsumeRootMotionDelta（轉身使用）、GetTriggeredEvents（動畫事件）與 ApplyFootIK 皆已實作 |

`TryStartAction()` 已實作 CombatIdle、RunTurn180、DashForward／Backward、AttackA／B／C、HeavyAttack、AirHeavyAttack、DoubleJump；A／B 的收刀不是獨立動作，而是 A／B 內的收刀階段。符合接地、前置狀態與素材條件並開始播放時回傳 `Started`；等待動畫退出位置時回傳 `Pending`，仍維持來源動作；不符合時回傳 `Rejected`。重攻擊蓄力、Pod 抓取／放手、自爆與互動／鎖定入口仍回傳 `NotImplemented`。Pod 的 Try 方法回傳 false。動畫事件、劍的攻擊形狀與命中傷害已實作，詳見「Lucian 動作與動畫事件分工」。Foot IK 已接入，詳見下節。未新增缺少素材的動畫狀態到載入清單。

更新位置依序是：受擊反應 → 區域移動輸入 → 動作輸入 → 行動狀態 → 移動／跳躍 → 動畫播放 → Body Collider 同步 → Foot IK → 裙布模擬 → 動畫事件 → 裝備掛接 → 刀的攻擊形狀 → Pod 射擊入口。RunTurn180 在移動前取樣，將 Hips 水平位移與 Yaw 差分交給角色並從姿勢扣除；有設定前進距離的 A／B／C 也在移動前取樣，按當幀播放區間計算推進距離，再執行地形移動解算。其他動畫保持移動後取樣，每幀只推進播放時間一次；切換動畫時的零秒取樣不推進時間。離開轉身與後閃時，Animator 從補正後的姿勢開始混合。死亡時關閉操作、停止 Pod 射擊並進入 Dead，死亡演出與延後刪除仍待實作。

2026-10-12：有現成素材的動作已接入操作。移動時按 Shift／RT 前閃，無移動輸入時後閃；閃避保持開始方向，DashForward／DashBackward 各自保存最高速度 12、總時間 0.7、加速 0.08、減速 0.18。前／後閃 FBX 目前各僅 0.033 秒，動作期間保持最後姿勢，待完整素材替換。後閃素材的 90 度補正只作用於模型，角色朝向維持不變。Run 方向保留 0.25 秒，反向輸入達 120 度時播放 RunTurn180，旋轉由素材的 Root Motion 決定。

H／滑鼠左鍵開始 A；A 結束前 0.12 秒可預輸入 B，B 的 80% 接續點前 0.12 秒可預輸入 C。預輸入只保留一筆：符合該動作接收條件的後輸入會覆蓋前一筆，連同方向與有效時間一起更新；不符合接收條件的輸入直接忽略，保留前一筆。長按不自動連段。A／B 未接續時播放各自收招，收招上限 0.5 秒，最後 0.1 秒可被移動取消；收招期間重新按攻擊可立即接續。C 上限 1.5 秒。攻擊本體限制水平移動，B／C 在 0.12 秒內轉向接續輸入方向。同一幀的輸入依閃避、接地跳躍、轉身、攻擊、重攻擊、空中跳躍的順序處理；閃避被接受（開始、開始等待或存為預輸入）時，同一幀的其他動作輸入不處理，同時按下的攻擊只切換為戰鬥模式。會擊退的被擊（中擊、重擊）視為強制中斷：結束目前動作、清空預輸入與開始等待，擊退期間不接受任何動作輸入；只有晃動的輕擊不影響動作與預輸入；死亡同樣清空。被擊退落地後的受身尚未實作。攻擊與閃避限接地，離地後回到空中流程。Normal／Combat 持續獨立決定收劍／持劍與待機，行動結束後依目前模式與輸入返回。

Pod 抓取、一般互動、自爆與死亡演出仍有未完成項目；鎖定目標選取與暫停選單已接入。道具與手電筒目前僅預留輸入。

動作的預設設定分成兩組：動作規則（位移、連段、取消、判定形狀）與播放方法（各動作段階的 `Playback`：播放速度、播放範圍；事件由各動作的 `Events` 持有，可用 `phase` 指定所屬段階）放在 `LucianActionSettingsSet`，素材本身的性質（檔案、循環、預設混合、Foot IK、朝向修正）放在 `LucianAnimationDefinitionSet`。兩組的值分別寫在 `assets/settings/lucian.json` 的 `actions` 與 `assets/settings/lucian_animations.json` 的 `animations`，涵蓋 Idle、CombatIdle、Walk、Jog、Run、RunTurn180、DashForward／Backward、AttackA／B／C 與收招、HeavyAttack、AirHeavyAttack、JumpStart、AirIdle、Land、DoubleJump；未填項目沿用同檔 `actionDefaults`／`defaults` 的共通值。例如調整 `actions.AttackA.phases` 的階段位移或播放設定，或在動畫定義中調整 `footIKEnabled`，不需要重新編譯；鍵名與有效範圍以目前 JSON 與讀取器為準。目前動作與動畫同名、一對一對應；`DoubleJump` 播放 JumpStart 動畫並沿用 `actions.JumpStart.playback`，不能另寫 `playback`。循環動畫不能指定停止位置（`holdClipRatio` 小於 1），兩份資料互相矛盾時角色不建立。空中重攻擊的上升、滯空、落下及落地等階段放在 `actions.AirHeavyAttack.phases`。

角色各自持有可修改的 `LucianActionSettingsSet` 與 `LucianAnimationDefinitionSet`，動畫控制器讀動畫定義，並讀角色依動作設定組成的「動畫狀態 → 播放方法」表，不另存副本。`GetActionSettings()`／`SetActionSettings()` 與 `GetAnimationDefinitions()`／`SetAnimationDefinitions()` 是編輯器的統一入口；可即時改變播放速度、循環與其他數值，保留當前再生時間。動畫檔案在初始化時載入，初始化後修改檔名的要求會被拒絕，需重新初始化。無效數值保留原設定。攻擊轉向時間 0 表示直接轉向；Debug 的角色設定編輯器可套用、重新載入並儲存動作與動畫設定；轉場設定存入 `assets/settings/lucian_animation_transitions.json`。

參數依動作與階段分組：各動作的共通項目及差異放在 `actionDefaults` 和 `actions`，階段資料放在各動作的 `phases` 並參照 `phaseDefaults`；A／B 的揮刀與收招是同一動作的不同階段。播放設定、事件與取消時機依目前 JSON 和讀取器驗證。Foot IK 的接觸範圍下限由動畫定義的 `footIKMinContactRange` 設定。

2026-10-12：AttackA／B／C 的區塊各自包含 `ForwardDistance`、`MoveStartClipRatio`、`MoveEndClipRatio`。距離預設 0，播放區間預設 0.2～0.5（A／B／C 與重攻擊目前設為 0.1～0.3）；設定非零距離後，在區間內按播放進度線性推進。A 使用開始時的角色前方，B／C 使用接續指定方向，沒有方向輸入時使用原本前方。位移交給既有移動元件處理地形、滑牆與 Body Collider；被擋掉的距離直接消耗，不在後續幀補推。距離必須是非負有限值，區間必須滿足 0 ≤ 開始 < 結束 ≤ 1；連段或動作結束中斷尚未走完的區間時，不補走剩餘距離。

2026-10-22 的歷史紀錄（下述 `recovery` 格式已被目前的 `phases` 取代）：A／B 與收刀合併為同一個動作的兩個階段。揮刀播完後，動作仍是 AttackA／AttackB，進入收刀階段並播放收刀動畫（動畫狀態 `AttackARecovery`／`AttackBRecovery` 與轉場資料不變）；攻擊判定、前進、轉向與連段受付只在揮刀階段有效，收刀階段的移動鎖定、閃避取消與崖邊處理使用 `recovery` 的設定。收刀階段目前只支援 A／B，其他動作寫 `recovery` 會回報錯誤；一般化的階段與整招 0%–100% 時間軸留待下一步。

重力 -24 是 `CharacterMovementComponent` 移動設定的預設值，不在動作設定內；JumpStart 區塊的 `JumpVelocity` 預設 8.5，經 `SetActionSettings()` 同步到角色持有的移動元件，DoubleJump 區塊的 `JumpVelocity` 預設同為 8.5，供二段跳使用。起跳速度必須是有限的非負值（二段跳必須為正），無效設定保留原值。Jump 仍設定初始垂直速度，再由重力更新；修改設定不重設目前垂直速度。

## Lucian アクションコントローラー：遷移規則と実行

各アクションの流れは対応する `LucianAction_<動作名>.cpp` から読む。開始、毎フレームの更新と終了、専用の移動、着地処理、専用の先行表示をまとめている。調整値と遷移のタイミングは `assets/settings/lucian.json`、データ構造は `LucianActionSettings.h` にある。

| ファイル | 役割 |
|---|---|
| `LucianActionSettings.h` | キャラクターごとに保持するアクション設定：移動、連携、キャンセル、判定形状 |
| `LucianAnimationDefinition.h` | 素材ファイル、ループ、Foot IK、モデルの向き補正（再生方法とイベントは動作設定が持つ） |
| `LucianActionController.h/.cpp` | 現在のアクション、入力バッファ、実行データを保持し、入力、時計、イベント、更新順を管理する。switch から各アクションの開始、更新、先行表示を呼び出す |
| `LucianCharacter.h/.cpp` | リソース初期化、操作意図、モード、Body／IK／装備の同期、並行操作、ダメージ通知、描画 |

Locomotion と排他アクションの区別は維持し、Walk／Jog／Run などの再生の違いはアニメーション状態で表す。`GetActionState()`、`TryStartAction()` は従来どおり利用でき、現在のアクションと入力バッファは ActionController だけが変更する。通常／戦闘モードは引き続きキャラクターが保持する。

`CanStartAction()` は遷移先自身の開始条件を判定し、新しい入力、入力バッファ、操作ヒントで共用する。遷移元のアクション、入力、時間範囲は JSON の遷移規則で決める。`BeginAction()` は方向の水平化と全状態の switch 分岐だけを行い、各ファイルの `BeginAttackA()`、`BeginDashForward()` などを呼ぶ。通常のアクションは `BeginActionAnimation()`（表示の開始に成功した場合のみ続行）、`InitializeActionState()`（以前の判定を閉じて状態を設定）、`ResetForActionStart()`（時計・入力バッファ・走行方向の記憶・攻撃の旋回をリセットし、開始時の向きを記録）を順に呼ぶ。走行意図、抜刀、方向、跳ね上がりの要求は各アクションファイルに記述する。地上ジャンプは物理への要求だけを送り、二段ジャンプは先にジャンプアニメーションを再開する。CombatIdle は表示だけを切り替えて時計と入力バッファを維持する。いずれも `Locomotion.cpp` で個別に処理する。

A／B の揮刀と収刀の流れは同じでも個別に保持する。共通の抜刀と方向計算には `AttackCommon.cpp` の `EnterSwordAttack()` を使う（A／空中攻撃は方向転換しない）。同一フレームの入力順、1 件の入力バッファ、押下時の方向、遷移のしきい値、回避後の走行継続条件を維持する。物理とアニメーションはそれぞれ毎フレーム一度進める。着地時のジャンプ入力バッファは初速だけを追加し、時間の積分は繰り返さない。

履歴（2026-10-13）：既存の調整値と素材は維持した。当時は重攻撃、二段ジャンプ、Pod の把持／解放、自爆、命中ダメージ、死亡演出が未実装だった。その後、重攻撃、二段ジャンプ、命中ダメージは実装された。キャラクター本体は 938 行から 361 行になった。実際の `.vcxproj` の Debug／x64 ビルドは警告 0、エラー 0 で成功した。記録：`build/ActionController-20261013/Debug-x64.log`。`build/ActionController-20261013/Run.cmd` は実際の素材とウィンドウなしの WARP を使い、リファクタリング前後の 1,810 フレームを比較した。アクション、位置、向き、アニメーション進行、入力バッファは一致した。ゲームウィンドウは起動していない。

### 読み方ガイド

一つのアクションを読む場合は、対応する `LucianAction_<動作名>.cpp` を開き、`Begin…` → `Update…` の段階進行と終了 → 専用移動 → `Land…`（存在する場合）→ `Select…EarlyTransition`（存在する場合）の順に読み、`lucian.json` の phases／playback／events／transitions と照らし合わせる。共通計算が必要なら `AttackCommon.cpp`、呼び出しタイミングを調べるならコントローラーを見る。下図は処理順を示し、ファイル名の共通接頭辞 `LucianAction_` は省略している。

```
毎フレーム LucianCharacter から呼び出す
HandleInput（LucianActionController.cpp）
  └ 「現在の状態の遷移規則」（lucian.json の transitions／freeTransitions）を順に試し、前にある規則を優先する
       TryTransition：入力と条件が成立 →
         ├ 時間範囲内で CanStartAction（遷移先自身の条件）が成立 → BeginAction → アクションの Begin…
         └ 時間範囲前で bufferSeconds 内 → 1 件の入力バッファに保存
Update（LucianActionController.cpp）
  1. UpdateCurrentAction       先に入力バッファを消費（TryConsumeBufferedAction）し、次に「長押し」の規則を試し、最後に現在のアクションの終了を判定
  2. アクション時計とアニメーションのサンプリングを進め、DispatchActionEvents が通過したイベントを発行
  3. ApplyMovement          アクションに応じた水平速度を移動コンポーネントへ渡す（Locomotion.cpp）
  4. UpdateLocomotionState  先に空中アクション自身の着地／段階処理を呼び、通常移動／ジャンプ／着地を選ぶ（Locomotion.cpp）
  5. 時間を進めた後、もう一度 UpdateCurrentAction を実行
  6. UpdateEarlyTransition  入力バッファを優先し、それ以外はアクションの Select…EarlyTransition を呼ぶ。通常状態は SelectLocomotionEarlyTransition に任せる
アクション終了：FinishAction  Locomotion に戻り、入力バッファを消去
```

| 確認したい内容 | 場所 |
|---|---|
| 遷移できるアクションとタイミング（連携、キャンセル、長押し派生、待機からの開始） | **`lucian.json` の `transitions`／`freeTransitions`**。規則を読むコードはコントローラーの「接続規則」区間 |
| 遷移先自身の条件（二段ジャンプ回数、走行中の方向転換方向） | `CanStartAction()` |
| 入力バッファ | `TryTransition()`、`TryConsumeBufferedAction()` |
| 複数 phase、Hold の溜め | `EnterPhase()`、`IsPhaseFinished()`、`UpdateHoldRelease()` |
| 各アクションの全体の流れ（開始、段階進行と終了、専用移動、着地、専用の先行表示） | 対応する `AttackA`／`AttackB`／`AttackC`／`HeavyAttack`／`AirHeavyAttack`／`AirAttack`／`SpinAttack`／`PodHold.cpp`。専用の先行表示がない場合は地上の通常表示を使う |
| 攻撃共通の仕組み（抜刀と方向、前進距離と方向転換、回転、終了時の向き、ドローン追従の向き） | `AttackCommon.cpp` |
| 回避／走行中の方向転換 | `Dash.cpp`／`RunTurn.cpp`。移動後の姿勢補正は `RebaseRunTurnBlend()`、移動前のスナップショットと移動後の呼び出し順はコントローラーが保持する |
| 通常移動、ジャンプ／二段ジャンプの開始、CombatIdle、通常表示と先行表示 | `Locomotion.cpp` |
| 空中アクションの着地 | `AirAttack.cpp` の `LandAirAttack()`、`PodHold.cpp` の `LandPodHold()`、`AirHeavyAttack.cpp` の `UpdateAirHeavyAttack()`。移動後の `UpdateLocomotionState()` から呼ぶ |
| アクション専用の先行表示 | `AttackA`／`AttackB.cpp` の `Select…RecoveryEarlyTransition()` と `AirHeavyAttack.cpp` の `SelectAirHeavyAttackExitEarlyTransition()`。表示を選ぶだけで、遷移を早く実行しない |
| アクションイベント（判定、エフェクト、音声） | `AnimationEvents.cpp` |
| 操作ヒント | `Hints.cpp` |
| 空中攻撃 | `AirAttack.cpp` |
| 全アクション／状態／アニメーションの一覧と分類 | `LucianActionTable.h` |

先行表示は既存の候補選択を維持し、対応範囲を広げていない。共通処理では先に入力バッファを処理する（地上ジャンプは物理更新で開始するため先行表示しない）。A／B は収刀または長押し回転、C は長押し回転を選び、空中重攻撃は CombatIdle を固定で先行表示する。専用の先行表示は従来どおり「排他かつ接地」の位置でのみ呼ぶ。`FinishAction()` の共通状態の消去、`AnimationEvents.cpp` のイベント配信、`CloseAttackHitbox()` による剣判定の停止は引き続きコントローラーが管理する。各アクションはそれらを呼び出し、処理を複製しない。

### 動作的分類

每個動作狀態的分類都寫在 `LucianActionTable.h` 的 `kActionStates` 一列，程式只查表。

| 狀態 | 控制 | 地點 | 長度 | 揮刀 | 可當接續目標 |
|---|---|---|---|---|---|
| Locomotion（待機／走／慢跑／跑）、CombatIdle | 一般 | 地上 | 不定長 | | 否（自動選擇） |
| JumpStart、DoubleJump | 一般 | 地上→空中／空中 | 固定 | | 是 |
| Airborne | 一般 | 空中 | 不定長 | | 否（自動選擇） |
| Landing | 一般 | 地上 | 固定 | | 否（落地時自動） |
| RunTurn180、DashForward、DashBackward | 排他 | 地上 | 固定 | | 是 |
| AttackA、AttackB、AttackC、SpinAttack | 排他 | 地上 | 固定 | ✓ | 是（SpinAttack 只從 A／B／C 接續） |
| HeavyAttack | 排他 | 地上 | 不定長（蓄力） | ✓ | 是 |
| AirAttack | 排他 | 空中 | 固定 | ✓ | 是 |
| AirHeavyAttack | 排他 | 空中→地上 | 不定長（滯空、下墜） | ✓ | 是 |
| PodHold | 排他 | 空中 | 不定長 | | 是 |
| SelfDestruct | 預留（未實作） | | | | 否 |
| Dead | 終止 | | | | 否 |

- **一般**：使用共用的 `freeTransitions`，由一般移動的判斷選擇狀態；過程中隨時可以出招。
- **排他**：自己決定何時結束，有自己的 `transitions`；一般移動的判斷不會蓋過它。
- **不定長**：含有結束時間無法事先算出的段落（等放開按鍵、等落地）。這種動作的規則不能用「整個動作的進度」，要指定段落（例如 `"phase": "Main"`）。
- **可當接續目標**：規則的 `target` 只能寫這一欄為「是」的動作；寫其他狀態會在啟動時報錯，F3 的下拉選單也不會列出。

### 接續規則（transitions）

「什麼時候能接什麼招」全部寫在 `assets/settings/lucian.json`，不寫在程式裡。每一條規則是：**在這個時間範圍內、按了這個鍵、滿足這些條件，就接到這個動作**。

- **自己決定何時結束的動作**（攻擊、閃避、跑步轉身、空中攻擊、抓無人機……）：寫在該動作的 `transitions`。
- **一般狀態**（待機、移動、空中、落地）：寫在最上層的 `freeTransitions`，例如「地上按攻擊出 A、空中按攻擊出空中攻擊、空中按住跳躍抓無人機」。
- 規則**由上往下試**，第一條成功開始（或存成先行入力）的規則就決定結果，所以排在前面的優先（例如閃避排在攻擊前面）。

| 鍵 | 意思 |
|---|---|
| `input` | `attackPressed`／`attackHeld`／`heavyAttackPressed`／`jumpPressed`／`jumpHeld`／`dashPressed`／`move`（推搖桿且不是慢走） |
| `target` | 接到的動作（`LucianActionTable.h` 的狀態名稱，寫錯會在啟動時報錯） |
| `phase` ＋ `startPhaseRatio`／`endPhaseRatio` | 在某個段落的進度範圍內有效；不寫 `phase` 時用 `startActionRatio`／`endActionRatio`（整個動作的進度）。省略表示整個動作。`freeTransitions` 不寫範圍 |
| `grounded` | `true` 只在地上、`false` 只在空中；不寫表示不限 |
| `hasDirection` | `true` 要有推搖桿、`false` 要沒推；不寫表示不限 |
| `bufferSeconds` | 範圍開始前多少秒內按下，就先記住、範圍一開就出招（只用於按下類的輸入） |
| `holdSeconds` | 規則有效的期間要持續按住多久才觸發（只用於按住類的輸入）；條件不成立、放開或換動作時重新計時 |

例：A 的連段與取消（實際內容見 `lucian.json`）

```json
"AttackA": {
    "transitions": [
        { "input": "dashPressed", "target": "DashForward", "phase": "Recovery", "startPhaseRatio": 0.0, "endPhaseRatio": 1.0,
          "grounded": true, "hasDirection": true, "bufferSeconds": 0.15 },
        { "input": "attackPressed", "target": "AttackB", "startActionRatio": 0.4642857, "endActionRatio": 1.0,
          "grounded": true, "bufferSeconds": 0.12 },
        { "input": "attackHeld", "target": "SpinAttack", "phase": "Main", "startPhaseRatio": 1.0, "endPhaseRatio": 1.0, "grounded": true }
    ]
}
```

目標動作本身的條件（例如二段跳是否已用過、跑步轉身是否真的反向）由 `CanStartAction()` 判斷，不寫在規則裡。F3 的 Actions 分頁可以編輯每個動作的「Transitions」以及「Free transitions」，包含排序（Move up）。

這取代了舊的 `cancelWindows`、`comboGateActionRatio`、`comboInputLeadSeconds`、`inputBufferSeconds`、`holdToStartSeconds`，以及原本寫死在程式裡的 A→B→C、長按接旋轉、空中出招等判斷；舊的數值都已原樣轉成規則。

### 新增動作的步驟

動作設定、動作狀態、動畫的清單都只寫在 `LucianActionTable.h`；讀取器、驗證、F3、`IsExclusive()`／`IsAirAction()`／`IsAttack()` 都從這裡取得。漏寫的地方大多會在建置時報錯：

1. 在 `LucianActionState`（`LucianActionSettings.h`）加入新狀態 → 建置失敗：`kActionStates` 少一列（`static_assert`）。
2. 在 `kActionStates` 補上一列：名稱、對應的動作設定、「排他／空中動作／攻擊」分類與「可當接續目標」 → 建置失敗：`CanStartAction`、`BeginAction`、`UpdateCurrentAction`、`UpdateEarlyTransition` 的 switch 沒有處理新狀態（C4062）。
3. 補上 switch 的 case，並新增 `LucianAction_<動作名>.cpp`：以 `Begin…()` 寫開始處理，再寫更新、結束、專屬移動；需要落地處理或專屬提前預覽時也放在同檔。共用排程只呼叫這些函式，保持原有的輸入、動畫取樣、事件與物理更新順序；真正共用的攻擊計算放在 `AttackCommon.cpp`。
4. 在 `LucianActionSettingsSet` 加入設定成員，並在 `kActionSettings` 加一列（JSON 鍵名）。若需要新動畫，就在 `LucianAnimationState`、`LucianAnimationDefinitionSet` 和 `kAnimations` 各加一項（數量和順序都由 `static_assert` 檢查）。
5. 在 `lucian.json`／`lucian_animations.json` 加入設定 → 漏寫時，啟動時會回報缺少的鍵名。
   再在接續規則裡寫「從哪裡、按什麼可以接到它」（`transitions`／`freeTransitions`），不需要改程式。
6. 在 F3 的 `GetFieldUsage()` 標出新動作讀取的欄位（這一步沒有自動檢查）。

### 起步加速（Walk／Jog／Run）

一般移動依步法（Walk／Jog／Run）的設定加減速：從停止或低速開始時，先以 `startSpeed` 踏出，再以每秒 `acceleration` 加速到 `maxSpeed`；從較快的速度（例如 Run 換成 Walk、閃避剛結束）降回去時，以每秒 `deceleration` 減速。放開搖桿時，也以最後所用步法的 `deceleration` 滑行停下。這些值為 0 時就是立刻到達或立刻停止，也就是原本固定速度的手感。旋轉造成的減速（`minimumTurnSpeedScale`）另外乘在這個速度上。從閃避、攻擊等動作回到一般移動時，會沿用動作結束時的水平速度再加減速。目前的數值只有 Walk 會加速（`startSpeed` 1.0 → `maxSpeed` 3.0，`acceleration` 9.0）；Jog／Run 的 `startSpeed` 等於 `maxSpeed`，所有步法的 `deceleration` 都是 0。實作在 `LucianAction_Locomotion.cpp` 的 `StepLocomotionSpeed()`。

### 空中攻擊（AirAttack）

空中按輕攻擊時出招：先小幅彈起（初速為 `actions.AirAttack.jumpVelocity`），再維持 `DX11_Lucian_SF_Sword_Air_Anim.fbx` 的固定姿勢，在空中水平旋轉 `phases[0].spinTurns` 圈，持續 `durationSeconds` 秒。彈起不算跳躍，不消耗二段跳次數，也不觸發跳躍的動畫與事件。旋轉時保留出招前的水平慣性，不接受移動輸入。轉完回到空中待機落下；途中落地就直接中斷並落地。不論轉完或中途落地，角色都會轉向搖桿方向（沒有輸入時回到出招時的朝向），不會停在轉到一半的角度。空中可以重複出招，但旋轉中的再次輸入不會被受理，也不保留預輸入。`spinTurns` 是 phase 欄位（`phaseDefaults` 為 0），設成整數時，轉完會回到原本的朝向。攻擊判定跟著劍身，所以會隨旋轉繞一圈；但同一次出招對同一個敵人只命中一次。

### 空中抓無人機（PodHold）

在空中按住跳躍鍵超過 `freeTransitions` 裡 PodHold 規則的 `holdSeconds`（預設 0.25 秒），就會播放 `DX11_Lucian_SF_Air_Flote_Anim.fbx`（動畫狀態 `AirFloat`），無人機以 `drone.grabSpeed` 直線飛向左手（`Hand.L`）每幀的實際位置。距離小於 `drone.grabDistance` 時就固定在左手上（位置再加上 `drone.handOffset`），之後才開始滑翔：下降速度上限為 phase 的 `fallSpeed`（上升中仍受重力影響），水平方向依搖桿以 `maxSpeed` 移動，並以 `turnDegreesPerSecond` 轉向；接到手之前，則和一般空中一樣下落。

按住的時間只在空中的一般狀態下累計：放開跳躍鍵、落地、或開始抓取時歸零，所以放手後必須重新按住達到門檻才能再抓，次數不限。放開跳躍鍵或落地時放手；受擊沿用一般規則，Light 只扣血、繼續滑翔，Medium／Heavy 擊退並放手。抓住時無人機照常射擊；出空中攻擊或空中重攻擊時會放手，直接開始該攻擊。二段跳不受影響：在空中按一下跳躍鍵就是二段跳，之後繼續按住才會累計。放手後，無人機以原本的 `followRatePerSecond` 回到定位。

實作：動作狀態為 `PodHold`（抓取、持有、放手都在這一個狀態內），移動在 `LucianAction_PodHold.cpp`，追手與貼手在 `LucianDrone::UpdateGrab()`，左手位置由 `LucianCharacter::UpdateWeapons()` 傳入。`drone` 的三個值只能在 JSON 調整（F3 目前沒有無人機設定面板），其餘可在 F3 選 PodHold 調整。

### 長按派生：回轉攻擊（SpinAttack）

在地上打 A／B／C 時，如果揮刀段結束的瞬間輕攻擊鍵仍然按住，就不進入收刀（C 則是不結束），改為接入 `SpinAttack`。接入的時機是 A／B／C 各自 `transitions` 裡 `attackHeld → SpinAttack` 規則的時間範圍：A／B 是揮刀段（Main）的結尾，C 是動作進度 0.7 之後。中途放開的話，照原本的方式收刀或接下一段連段；已預約的連段（例如 A 中又按了一次要接 B）會優先執行。回轉攻擊沿用空中攻擊的 Sword_Air 固定姿勢，在 `durationSeconds` 秒內水平旋轉 `spinTurns` 圈，同時以 `maxSpeed` 往接入當下的方向直線前進（有搖桿輸入時用搖桿方向，否則用角色正面，之後不能轉彎）。轉完後面向前進方向，回到戰鬥待機。預設不會衝出平台邊緣（`allowLedgeFall: false`），也沒有接續規則，需要時可以在它的 `transitions` 加入。受擊沿用一般規則：Light 只扣血不中斷，Medium 擊退並打斷，Heavy 打飛並打斷。旋轉與收招朝向的處理和空中攻擊共用（`AttackCommon.cpp` 的 `ApplySpinRotation()`／`FaceSpinExit()`）；前進與結束在 `SpinAttack.cpp`，接入條件則在 A／B／C 的接續規則裡。

旋轉期間（AirAttack、SpinAttack）無人機不會跟著角色的朝向繞圈：跟隨的基準朝向由 `LucianActionController::GetFollowYaw()` 提供，AirAttack 用出招前的朝向，SpinAttack 用直線前進的方向（轉完時角色會面向的方向），其他時候用角色目前的朝向。2D 環繞軌道的預設方向也用同一個朝向。

### 攻擊判定（劍身膠囊）

所有攻擊動作的判定都是沿著劍身的膠囊：每幀依劍目前的姿勢，把劍身兩端轉成世界座標。兩端由劍模型邊界框最長的軸自動算出（從柄頭到切先），不需要另外調整；粗細由各動作的 `attackHitboxRadius` 決定（`actionDefaults` 為 0.3）。何時開關仍由 `HitboxOn`／`HitboxOff` 事件決定。舊的 `attackHitboxCenter`（角色前方的固定點）已移除。F2 的碰撞顯示可以確認膠囊的位置。

## Lucian 動畫轉場編輯器

2026-10-14：移植 V1 的每組 From → To 轉場設定與預覽，沿用 V2 的素材與動作許可規則。

| 檔案 | 責任 |
|---|---|
| `LucianAnimationTransitions.h/.cpp` | 每組轉場的設定、數值檢查與 JSON 讀寫 |
| `LucianAnimationController.h/.cpp` | 來源播放、待執行轉場、目標開始位置與預覽 |
| `Animator.h/.cpp` | 取樣姿勢與 Linear／SmoothStep 混合 |
| `ImGui_LucianAnimationEditor.h/.cpp` | （僅 Debug）F3 的參數、時間圖、預覽與存檔操作 |

F3 → Scene Contents 選取玩家 → Inspector 的 **Player (Lucian) settings** → **Open Lucian Editor (actions / animations / transitions / body)** 開啟 Lucian Editor (F3) 視窗的轉場編輯，預設選擇 AttackARecovery → CombatIdle。可調整 Start Mode（Immediate／Early Exit Time／Before Action End；Before Action End 在動作結束前 Blend Seconds 秒開始先行混合，給長度由按壓決定的閃避用，Exit Clip Ratio 停用）、Exit Time Start（來源 0～1）、Blend Seconds、Target Start Time（目標 0～1 或秒）、Blend Curve 與 Preserve Current Pose。Immediate 時保留退出位置欄位但停用。秒數依目前狀態的播放速度換算，混合時間則使用實際秒數。

只保存已編輯的組合；未設定的組合沿用目標動作原有 `BlendSeconds`，保持原本動畫行為。Reset This Pair／Reset All Pairs 回到繼承值。播放速度由動作的 `playback`、Loop 由 `LucianAnimationDefinitionSet` 持有，不重複保存於轉場設定。動畫事件由動作端處理（見「Lucian 動作與動畫事件分工」），轉場編輯器沒有 Event Policy 控制項。

**Play From State** 暫停該角色的操作與位移並播放來源；**Start Blend To Target** 依參數要求轉場；**Preview Time** 可重設目前播放位置；**Stop Preview** 回到目前模式的 Idle／CombatIdle。關閉視窗、隱藏 F3 或更換選取物件也會退出預覽。時間圖表示兩段素材的位置與混合區間，不表示實際遊戲動作許可窗口。

轉場編輯器 Shared transition settings 區塊的 **Save animation transitions** 與 **Reload animation transitions** 使用 `assets/settings/lucian_animation_transitions.json`，經 `AssetPath::Resolve()` 解析素材路徑。新角色初始化時自動讀取；缺檔或內容錯誤會回報失敗並保留原檔。重新載入錯誤時保留既有設定與原檔，Save 使用 JsonFile 的暫存後取代方式。各角色在執行時各自持有轉場設定；Save 不自動覆寫其他已存在角色的設定。

Immediate 與 After Exit Time 在動作規則允許並提出要求後生效。After Exit Time 延後的是已允許的動畫轉場，不另行取消攻擊鎖定或提早放開收招。攻擊、閃避與轉身在動畫真正開始的瞬間才設定正式動作、方向與計時；等待時保留來源，重複要求不重設捕捉方向，閃避仍優先於攻擊。失去接地、傷害、死亡或停用必要輸入時取消待執行要求。來源循環跨過 100% 時也可開始轉場。目標開始位置略過的攻擊位移不補走，後續只計算實際取樣區間的距離。

Early Exit Time 讓已知的下一段動畫提前顯示，正式動作的計時、連段門檻、位移與輸入解鎖仍沿用原本規則。每組來源 → 目標都能獨立設定；攻擊到收招、收招／AttackC／Dash／轉身到目前輸入決定的待機或走跑、JumpStart 到 AirIdle、落地到待機或走跑，以及 CombatIdle 到 Idle 都會提供自然後續候選。有效先行攻擊或閃避輸入優先於自然後續，沒有輸入不會自動連段。下一步改變或先行輸入失效時，顯示會重新混合到適當動畫；正式接手已提前顯示的目標時不重播該段顯示。尚未實作的動作不會因為新增轉場設定而開始執行。

例如 AttackARecovery → CombatIdle 選 Early Exit Time，Exit Time Start = 0.3，Blend Seconds = 0.25，會在來源完整 clip 的 30% 處開始混合。介面同時顯示換算後的 Source exit 秒數與動作 DurationSeconds 上限；退出點要早於動作結束才有提前效果。Early 不會延後原本已允許的正式動作；只有角色預覽會等待指定退出點。F3 另外分別顯示 Action animation 與 Displayed animation。動畫控制器只有一個 Animator 負責畫面；正式動作的素材播到哪裡由 Action 時計（`m_ActionClock`）另外計算，不讀 Animator，所以提前顯示混合到下一段時，正式動作的時間不受影響。

## Lucian Foot IK

2026-10-12：`LucianAnimationController` 直接持有 `FootIK`，在角色接地時於動畫取樣與當幀移動解算後修正局部姿勢，再由 `Animator` 重建裝備與蒙皮所用的行列。一般順序是移動／接地 → 動畫取樣 → Foot IK → 裝備掛接；RunTurn180 與有前進距離的攻擊提前在移動前取樣，IK 仍在移動後。修正不改角色 Transform 或 Body Collider。初始化與位置編輯也會更新腳的姿勢。

動畫定義的 `footIKEnabled` 由 JSON 的 defaults 與各動畫設定決定；C++ 欄位為 `IsFootIKEnabled`。動畫控制器從角色獨立的 `LucianAnimationDefinitionSet` 讀取開關，狀態間、角色間互不共用設定。`ApplyFootIK()` 集中檢查接地與目前狀態的開關，false 時保留當次動畫取樣姿勢。初始化、位置編輯與直接播放預覽亦遵守此入口。開關在下一次動畫取樣與 IK 更新時生效；當時只提供開關，未加入平滑權重、編輯器控制項或設定檔保存。

`EnvironmentSurfaceQuery::FindSurface()` 是共用的表面查詢入口，依指定世界 X/Z 與高度範圍，從地面 Quad、OBB 平台、直立圓柱與 Ramp 選擇最高表面，回傳位置、高度與法線；不持有角色或 IK 狀態。

沿用 V1 的 UpperLeg／LowerLeg／Foot／Toes 雙腿解算、足底方向 `(0, -0.1, -1)`、旋轉後 Toes 接觸補正與膝蓋基準方向 ±35° 限制。往上查詢 0.5、接觸容許 0.06（也是往下查詢的距離）、判定點目標高度（`SoleOffset`）0.04、位置／旋轉權重各 1；各動畫可用 `FootIKMinContactRange` 擴大接觸範圍，Idle 與 CombatIdle 的接觸範圍為 0.75。空中略過 IK，一般狀態不強拉抬起的腳。接觸仍採每腳單一 Toes 點，未加入骨盆修正或多點腳底模型。

## F3 關卡編輯（Debug）

F3 開啟（Debug 限定）的工具視窗，預設停靠為左側 **Scene Contents (F3)**、右側 **Inspector (F3)**，下方為 **Runtime Camera**、**Runtime Lighting**、**Performance**，以及需要時開啟的 **Lucian Editor (F3)**（舊名 Animation Transitions）與 **Rendering / Post Process (F3)**。Windows 選單可重開各面板或 Reset layout。

Scene Contents 列出關卡的 Objects、Areas、Camera profiles、Lighting profiles，以及 Shared settings (all stages) 的共通設定頁（含 Rendering），可新增（Ground／Platform／Ramp／Cylinder／Enemy Robot）、複製與刪除物件及 Area，也提供 New stage／Open／Save／Save as。**Stage settings** 可用三角收合，名稱點一下開啟關卡設定頁，展開後是 New type／Add object／Place with mouse／Add area 這組新增工具。在 Scene Contents 的任一項目上雙擊，會開啟 Inspector 並切到最前面（即使它被同一組的其他分頁蓋住）。玩家只能編輯，不能複製、刪除或停用。選取只保存配置 ID，每次重新查找。

Inspector 依選取項目編輯：物件的 Active、Transform、尺寸與 Tint（隨關卡儲存）；Outline 同類型共用，按物件頁 Shared settings 的 **Edit outline (all <類型>)** 跳到 Rendering 頁編輯，以頁首的 **Save** 存入 `rendering.json`；玩家與敵人的 Transform 是出生位置，修改時同步移動現有角色；玩家另有 **Player (Lucian) settings** 進入 Lucian 共通頁（Face SDF／AlphaDither 等 Lucian effects，以及開啟 Lucian Editor 的 **Open Lucian Editor (actions / animations / transitions / body)**），並顯示執行中的位置、體力、接地、Velocity 與動畫狀態；Area 的範圍、優先順位與移動模式；Camera／Lighting profile；Rendering 頁的全域陰影設定。Runtime Camera／Runtime Lighting 顯示目前作用中的相機與光源值。

編輯結果先驗證，再在既有的安全更新位置反映到現有世界；Scene Contents 的 Save 只把關卡配置寫回關卡 JSON；共通設定（Lucian 外觀效果、渲染設定、Outline、動畫轉場等）不隨關卡儲存，要用各自面板的 Save 存檔。未儲存的變更會在 New stage／Open 之前確認。遊戲物件因遊玩而移動或死亡的結果不會回寫作者配置。

F3 顯示期間滑鼠解除第三人稱的隱藏／限制；只有 ImGui 的 WantCaptureMouse 為 true 時才攔截滑鼠（F3 關閉而只顯示 F1 上端列時也一樣），其餘場景區的點擊交給遊戲（F1 編輯模式中為選取／放置，見下方）。ImGui 使用鍵盤時，遊戲操作、F1 及 0 切場景不接收該鍵盤輸入，F2／F3 仍可使用。關閉 F3 後恢復原本的滑鼠視角操作。未進入 F1 編輯模式時，只開 F3 不會暫停世界更新、動畫及手把操作。

### F1 編輯模式

GameScene 遊玩中按 F1 進入編輯模式（暫停選單、Photo Mode、讀取中與勝利演出時不能切換），再按 F1 離開；離開時還原進入前的相機視點，編輯模式也會在場景切換、清除世界或遊戲流程結束時自動關閉。編輯模式中停用角色操作，相機改為編輯相機；與 Photo Mode 一樣，使用 WASD／Q/E 或手把移動，按住右鍵拖曳、IJKL 或手把右搖桿旋轉。編輯模式中不能從暫停選單開始 Photo Mode；編輯模式中的左鍵（含 Ctrl＋左鍵）一律作為下述的選取／放置。

- **暫停／模擬**：進入時預設暫停，物件、子彈、碰撞、粒子與關卡勝敗條件都不前進，相機、Area 設定與編輯的反映照常進行。Scene Contents 上方的 **Simulate world** 勾選後世界照常更新；每次進入或離開編輯模式都回到暫停。
- **上端列**：F1 或 F3 任一開啟時，畫面最上方顯示一列。左側為 Windows 選單與 **EDITOR (F1) ON／OFF**，編輯模式中其後接 PAUSED／SIMULATING 與目前的 SELECT／PLACE／MOVE，PLACE／MOVE 時再加可點擊的 **Cancel**（與 Placement Tools 的 Select objects / cancel placement 相同，回到 SELECT）；右端為 **TOOLS (F3) ON／OFF**。ON 以綠色、OFF 以灰色顯示，兩者都可點擊切換，效果與按 F1／F3 相同（F1 不能切換的情況下 EDITOR 項目變灰）。只開 F1 時選 Windows 選單的面板，會開啟該面板並同時開啟 F3。操作提示（左鍵的作用、右鍵拖曳／IJKL／右搖桿看向）在游標移到 EDITOR 項目上時顯示。
- **選取（SELECT）**：左鍵點擊場景，選取游標射線最先碰到的有效物件碰撞體（略過停用物件與攻擊／受擊判定），同步到 Inspector。沒碰到物件時保留原本的選取。
- **放置（PLACE）**：F3 的 Scene Contents 選類型後按 **Place with mouse**，或選取物件後按 **Place copies of selected**。預覽以線框（角色為十字）畫在 **Placement base Y** 的水平面上，不是游標下的表面；**Snap XZ** 依 **Grid spacing** 對齊物件原點，**Show placement grid** 顯示格線。左鍵放置一個新物件並選取它，可連續放置；**Select objects / cancel placement** 回到選取。玩家不能放置。
- **移動（MOVE）**：選取物件後按 **Move selected with mouse**，預覽跟隨游標，左鍵確定位置並回到 SELECT。**Use selected height** 把基準高度設為選取物件的高度，**Snap selected XZ** 把選取物件對齊格點。
- 游標在 ImGui 視窗或上端列上（WantCaptureMouse）、有彈出選單或按住右鍵時，不進行選取／放置。
- **儲存**：放置與移動和 Inspector 的編輯一樣，先驗證，再在既有的安全更新位置反映到世界；寫入檔案仍需按 Scene Contents 的 Save／Save as。

## F2 模型法線顯示

（Debug）F2 切換 Gizmos 整體顯示／隱藏，保留各類別選擇；F3 的 Gizmos 視窗可分別選擇碰撞體、Trigger、Foot IK、Area、選取標示及模型法線。啟用模型法線選項後可調整 Normal length，預設 0.05 世界單位，範圍 0.005～0.2。

法線以青色根部到黃色尖端的線段表示方向。顯示場景內靜態／骨骼模型的頂點法線，包括 Lucian、劍、無人機與地形；骨骼模型沿用本幀骨骼姿勢和 Toon VS 的世界法線計算。接縫處同位置但不同法線的頂點各畫自己的線，可用於檢查裙子上下接縫。UI／Billboard 沿用 Sprite 繪製。

線段讀取場景深度、使用世界單位長度，繪製後恢復原有 Shader、拓撲、混色、深度與 GS 常數綁定。顯示模式與線長僅保留於本次執行。

## 陰影與 F3 視窗

Game 以成員持有 ShadowMapPass，先生成三層陰影，再繪製正常場景。Renderer 只提供 DX11 裝置與通用 GPU 操作，CameraManager 提供相機，SceneBase 提供光源，ObjectManager 提供世界物件集合。

ShadowMapPass 沿用 V1 的三層 CSM、PCF、穩定範圍與 texel 對齊、層間混合、法線偏移與 NdotL cutoff。初始化及重設共用 ShadowSettings 的 V1 保存值。陰影 PS 只寫深度，臉部維持原有 FaceSDF 分支；外部投影只在頭部的一點取樣（見「V1 Toon Shader」）。

物件透過 IsShadowCaster／DrawShadow 提交幾何。ObjectManager 每次走訪當前清單，所以新加入的地形實例自動參與投影。Lucian 同時提交本體、劍與 Drone；DrawShadow 不更新動畫、不繪製 F2 法線。

F3 統一顯示／隱藏 Scene Contents、Inspector、Runtime Camera、Runtime Lighting、Performance、Lucian Editor、Rendering / Post Process 等可獨立移動與縮放的視窗，各由 `ImGui_SceneEditor`、`ImGui_CameraDebug`、`ImGui_LightingDebug`、`ImGui_Performance`、`ImGui_LucianAnimationEditor` 繪製；陰影設定在 Scene Contents 的 Shared settings (all stages) → **Rendering** 頁，由 `ImGui_ShadowSettings` 繪製。

Rendering 頁可即時調整，頁首的 **Save** 把陰影、後處理與 Outline 一起存入 `rendering.json`，**Reload** 回到已儲存的值（有未儲存變更時先確認）；Scene Contents 的 Save 不儲存這些設定。同一頁也可從 **Rendering / Post Process (F3)** 視窗開啟。RenderingSettingsLoader 讀寫 `assets/settings/rendering.json`（Release 只讀取，儲存只在 Debug）；檔案缺少或格式錯誤時陰影保持關閉並回報錯誤、保留原檔，品質資源建立失敗保留原資源。

## HDR 與 Tone Mapping

Game 以成員持有 ToneMappingPass。不透明的 3D 世界（World3D：Lucian、劍、無人機、敵人、地形）先畫進 `R16G16B16A16_FLOAT` 的 HDR 描畫目標，`SU_Toon_AlphaDitherPS` 輸出 linear 值；接著 `ToneMappingPS` 以全螢幕三角形（`FullscreenVS`）讀取 HDR，套用 Exposure 與 V1 的 Khronos PBR Neutral，再轉成 sRGB 寫入 UNORM 畫面。V1 的 Tone Mapping 與 Output Transform 兩個 pass 在 V2 合為一個。

半透明物件、粒子、遊戲 UI、文字、Pause 選單與 ImGui 在 Tone Mapping 之後直接畫到畫面，與先前的外觀相同；半透明物件仍使用同一個深度緩衝。HDR 描畫目標在畫面尺寸改變後的第一個描畫時重建。背景色在 HDR 以等價的 linear 值清除，因此也會經過 Tone Mapping。

設定在 `assets/settings/rendering.json` 的 `toneMapping`（`enabled`、`exposure`，範圍 0.01～16），由 RenderingSettingsLoader 讀寫；Debug 在 **Scene Contents → Shared settings (all stages) → Rendering** 以 `ImGui_ToneMappingSettings` 即時調整（同一頁也可從 **Rendering / Post Process (F3)** 視窗開啟），並與陰影一起儲存。關閉時 HDR 直接截到 0～1，等同先前沒有 Tone Mapping 的結果。

## 模型外框

每個物件透過 `ModelAppearance::Outline` 持有外框設定，值依物件類型取自共通設定，共用模型及材質維持唯讀。一般繪製先提交本體，再以正面剔除提交各 Mesh 的外擴外殼；骨骼模型使用本幀已計算好的骨骼姿勢。

`NearDistance`／`FarDistance` 與 `NearExpansion`／`FarExpansion` 都使用世界單位。Shader 以物件原點到攝影機的距離，線性插值整個物件共用的外推量，再沿完成骨骼變形及縮放補正後的表面法線外擴。距離超出範圍時使用端點值；兩個距離相同時在該距離切換。外推量為 0 時完全不繪製外框。這是模型外擴描邊，內部線條依各 Mesh 的形狀與深度遮擋決定。

外框依物件 class（配置物件 stageGround／stagePlatform／stageRamp／stageCylinder／lucian／enemyRobot，以及 Lucian 持有的 lucianSword／lucianDrone）存在 `assets/settings/rendering.json` 的 `outline`：`defaults` 完整列出共通值，各類型只寫差異，沒寫的類型使用 `defaults`。目前 `defaults` 為關閉的黑色外框（距離 2／20、外推量 0.01／0.005），只有 `lucian` 開啟。`OutlineSettings` 的成員預設值是外框關閉的中性值；`outline` 讀取失敗時所有物件不畫外框並回報錯誤。

外框在 F3 的 Rendering 頁（Scene Contents 的 Shared settings (all stages) → **Rendering**，或 **Rendering / Post Process (F3)** 視窗）的 Outlines 區塊編輯：每個物件類型一個節點，另有 **Player sword**（LucianSword）與 **Player drone**（LucianDrone），可調整開關、顏色、近遠距離及近遠外推量，變更立即反映到同 class 的所有物件。Inspector 選取物件後按 **Edit outline (all <類型>)**，或在 Lucian 共通頁按 **Edit player / sword / drone outlines**，會跳到該頁並展開對應節點。頁首的 **Save** 與陰影、後處理一起存檔（外框只寫回與 `defaults` 不同的值），**Reload** 回到已儲存的值（有未儲存變更時先確認）。Tint 仍是各物件的設定，隨關卡 JSON 儲存。劍與無人機的外框由 SceneDefinitionApplier 建立 Lucian 時一併交給 Lucian 設定。

外框沿用 Toon Shader 的貼圖透明度、物件 Tint／Flash 與距離淡出。共用 GPU 設定使用 VS／PS 的 b9，CPU／HLSL 布局以 static_assert 檢查。無視窗 WARP 檢查入口為 `build/OutlineChecks/RunChecks.cmd`。

2026-10-13：物件持有重構。Game 持有 ObjectManager 與 CollisionSystem，相機／控制器由 CameraManager 持有，Scene 保留初始化、切換條件及光源／Toon 資料。切換先清舊世界，初始化失敗清理半成品。Visual Studio Community 2026 的實際 .vcxproj Debug／x64 建置成功；無視窗實際 Game／SceneManager 檢查通過共持、弱參照、延後增刪、碰撞歷史、切換／失敗清理、相機目標與 Shutdown。記錄：build/ObjectOwnershipRefactor/Build-Debug-x64.log、build/ObjectOwnershipRefactor/Checks.log。未啟動遊戲確認畫面或操作。

## Lucian 動作與動畫事件分工

2026-10-14：動作規則與動畫設定分開，保留動畫上編排事件的作業方式。`GetActionSettings()`／`SetActionSettings()` 調整位移、連段、取消與判定形狀；素材、播放速度、混合、Foot IK 和事件改用 `GetAnimationDefinitions()`／`SetAnimationDefinitions()`。動畫控制器不再讀取動作設定。

- `Source/Object/Character/Lucian/Action/LucianAction_AttackA.cpp`、`AttackB.cpp`、`AttackC.cpp`：各攻擊的開始條件、開始處理、自然結束、收招與事件入口。
- `Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp`、`RunTurn.cpp`、`Locomotion.cpp`：前後閃、轉身、普通走跑與空中／落地切換；各動作的流程（開始條件、何時結束、接什麼）放在各自的 `LucianAction_*.cpp`，多個攻擊共用的機制放在 `LucianAction_AttackCommon.cpp`。
- `Source/Object/Character/Lucian/Action/LucianAction_HeavyAttack.cpp`、`AirHeavyAttack.cpp`：地面／空中重攻擊的設定、開始條件與事件入口。
- `Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp`：把正式播放通知交給目前動作；共用判定開關、途中開始時的判定區間恢復，以及動作離開時的清理。
- `Source/Graphics/Animation/Animator.cpp`：共用事件走訪與播放 ID。開始位置以前的事件不補播，通過的事件按時間排序，循環與單幀跨過多個事件都支援；自然結束只通知一次，混合來源不另發事件。

時間點直接編輯 `assets/settings/lucian.json` 各動作的 `playback.events`，例如 `{"normalizedTime": 0.2, "name": "HitboxOn"}`。位置是完整 clip 的 0～1；事件在開始播放時複製到每個 Animator，資料檔在角色初始化時讀取。這份資料不由轉場編輯器的 Save 寫入。新事件的反應寫在動作事件入口，不讓播放元件直接操作角色或武器。

A／B／C 使用 V1 攻擊判定區間 0.20～0.65，與目前前進窗 0.10～0.30 分開。判定球初值為高度 0.9、前方距離 1.0、半徑 0.86，在動作設定中可個別改動，按角色 Transform 換算到世界座標。單幀通過整段判定區間仍提交一次當幀碰撞；取消、正式切換、死亡、開始預覽均立即關閉。先行顯示的下一動畫與預覽不發出遊戲判定事件。途中開始若落在已開啟的判定區間內，只恢復判定開關，不補播早先的演出事件。

此階段完成判定框與事件連接。當時未實作的命中扣血、斬擊特效、音效對應、重攻擊、Pod 與自爆仍保留待實作，沒有因為整理而加入新的操作或戰鬥規則；其中命中扣血與重攻擊其後已實作。

