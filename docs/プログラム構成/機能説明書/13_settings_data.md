# 第 13 章　設定資料與讀取

## 13.1 JSON 讀取與驗證

- `AssetPath::ResolveFilePath()` 以執行檔的位置為基準解析路徑。指定 `SSS_ASSET_ROOT` 可變更 `assets/` 的參照位置，`config/` 放在執行檔旁。[AssetPath.cpp](../../../Source/File/AssetPath.cpp)
- `JsonData::LoadAsset()` 讀取檔案，各讀取器依用途檢查 `formatVersion`、必要欄位和型別。`CheckKeys()` 會拒絕未列入允許清單的鍵。若要求全部欄位必填，也會檢查缺少的鍵。可省略的欄位與從 `defaults` 繼承的欄位依各檔案規則處理。[JsonData.cpp](../../../Source/File/JsonData.cpp)
- 數值範圍由 `ReadPositive()`、`ReadNonNegative()` 等函式檢查。起訖順序、參照其他設定等條件交由各讀取器驗證。錯誤訊息會指出檔案及欄位路徑，例如 `actions.JustEvadeAttack.lift.enemyFallSeconds`。
- 繪圖設定先檢查共用版本與頂層鍵，再驗證當前要求讀取的區塊。全域繪圖、外輪廓與 Lucian 外觀各自驗證。F3 Rendering 的儲存與重讀會一併處理全域繪圖與外輪廓，Lucian 外觀由 Appearance 分頁另外操作。一個區塊的值無效時，其他有效區塊仍可讀取。F3 儲存前會依序驗證原始文件與改寫後的候選文件，兩次都包含所有區塊。[RenderingSettingsLoader.cpp](../../../Source/Graphics/Settings/RenderingSettingsLoader.cpp)
- 驗證失敗時由使用方決定如何處理。無效的關卡不會開始。起動時若全域繪圖設定讀取失敗，採用中性設定繼續執行。足跡設定讀取失敗則停用足跡。本機設定與重讀失敗的處理依各項設定而定。

## 13.2 角色、戰鬥與動畫

F3 欄列出現行編輯畫面可變更的範圍。已建立的物件何時套用變更，見 [13.6](#136-儲存與重讀)。

| 設定檔 | 讀取入口 → 資料結構 | F3 可調整項目 | 使用章節 |
| --- | --- | --- | --- |
| [lucian.json](../../../assets/settings/lucian.json) | [LucianDataLoader::LoadCharacter](../../../Source/Object/Character/Lucian/Data/LucianDataLoader.h) → `LucianCharacterData`，包含 `LucianActionSettingsSet`、`LucianDroneSettings` 等 | Lucian Editor 的 Actions 調整動作、階段、接續及事件，Body 調整耳朵和裙擺，Combat 調整體力、移動、Foot IK、精準迴避及 Camera framing。Afterimage 調整殘像，Appearance 可調整無人機子彈的距離淡化。無人機跟隨及 `drone.shooting.muzzleEffect` 直接編輯檔案 | [1 玩家戰鬥](01_player_combat.md) · [1.11 鎖定](01_player_combat.md#111-鎖定的取得維持與解除) · [1.12 選敵與換敵](01_player_combat.md#112-選敵與左右換敵) · [2 劍與無人機](02_equipment_lockon.md) · [4 攝影機](04_camera.md) · [5 動畫](05_animation_ik_secondary.md) · [7 特效](07_effects.md) |
| [lucian_animations.json](../../../assets/settings/lucian_animations.json) | [LucianDataLoader::LoadAnimationDefinitions](../../../Source/Object/Character/Lucian/Data/LucianDataLoader.h) → `LucianAnimationDefinitionSet` | Animations 可調整動畫素材、循環和 Foot IK 等。速度與播放區間在 Actions 調整 | [5.1、5.5 動畫與 Foot IK](05_animation_ik_secondary.md) · [12.6 編輯](12_editor_debug.md) |
| [lucian_animation_transitions.json](../../../assets/settings/lucian_animation_transitions.json) | [LucianAnimationTransitions::Load](../../../Source/Object/Character/Lucian/Animation/LucianAnimationTransitions.h) → `LucianAnimationTransitions` | Animation blends 可調整起始方式、提前時間、混合時間及曲線等 | [5.2 動畫轉場](05_animation_ik_secondary.md) · [12.6 編輯](12_editor_debug.md) |
| [enemy_robot.json](../../../assets/settings/enemy_robot.json) | [EnemyRobotDataLoader::LoadCharacter](../../../Source/Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h) → `EnemyRobotData` | 近戰敵人的體力、移動、受擊、繞障、追蹤與放電等。放電的 `counterWarning`（警告種類 `justEvade`／`justParry` 與提前秒數）由共用的 [CounterWarningSettingsLoader](../../../Source/Object/Character/CounterWarningSettingsLoader.h) 讀寫 | [3 敵人](03_enemies.md) · [12.7 編輯](12_editor_debug.md) |
| [enemy_robot_ranged.json](../../../assets/settings/enemy_robot_ranged.json) | [EnemyRobotDataLoader::LoadRangedCharacter](../../../Source/Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h) → `EnemyRobotData`、`EnemyRobotShootingSettings` | 遠距離敵人的體力、移動、受擊、射擊條件與彈幕選擇等 | [3.4 遠距離攻擊](03_enemies.md) · [12.7 編輯](12_editor_debug.md) |
| [enemy_robot_animations.json](../../../assets/settings/enemy_robot_animations.json) | [EnemyRobotDataLoader::LoadAnimations](../../../Source/Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h) → `EnemyRobotAnimationDefinitionSet` | 敵人動畫的素材、播放與事件 | [3 敵人](03_enemies.md) · [5.4 動畫事件](05_animation_ik_secondary.md) |
| [bullet_patterns.json](../../../assets/settings/bullet_patterns.json) | [BulletPatternLoader::Load](../../../Source/Object/Projectile/Definition/BulletPatternLoader.h) → `BulletPatternSettings`。F3 使用 `LoadAll()` 取得清單 | 波數、發數、間隔、散射角度及瞄準方式等 | [3.4 彈幕](03_enemies.md) · [12.7 編輯](12_editor_debug.md) |
| [bullet_styles.json](../../../assets/settings/bullet_styles.json) | [BulletStyleLoader::Load](../../../Source/Graphics/Projectiles/BulletStyleLoader.h) → `std::vector<BulletStyleSettings>` | 顏色、外觀、混合模式與命中特效等 | [11.5 敵方子彈的批次繪製](11_resources.md) · [12.7 編輯](12_editor_debug.md) |
| [hit_stop.json](../../../assets/settings/hit_stop.json) | [HitStopSettingsLoader::Load](../../../Source/Core/HitStopSettingsLoader.h) → `HitStopSettings` | Hit stop 的強度別停頓時間，以及玩家或敵人受擊時是否啟用 | [1.6、1.9 戰鬥](01_player_combat.md) |
| [sword_trails.json](../../../assets/settings/sword_trails.json) | [LucianSwordTrailLoader::Load](../../../Source/Object/Character/Lucian/Data/LucianSwordTrailLoader.h) → `LucianSwordTrailStyleSet` | — | [7.4 劍光軌跡](07_effects.md) |
| [attack_warning.json](../../../assets/settings/attack_warning.json) | [GroundAttackWarning::Initialize](../../../Source/Object/Character/GroundAttackWarning.cpp) → 檔內的 `GroundAttackWarningSettings` | —。全敵人共用的地面攻擊範圍圈外觀（貼圖 `texture`、往上下貼地的高度 `verticalReach`）。半徑、顏色、顯示時機在各敵人的攻擊設定 | [3 敵人](03_enemies.md) |
| [ground_indicator.json](../../../assets/settings/ground_indicator.json) | [LoadGroundIndicatorSettings](../../../Source/Object/Character/PlayerGroundIndicator.h) → `PlayerGroundIndicatorSettings` | — | [10.2 著地點提示](10_ui_audio_input.md) |

## 13.3 繪圖、攝影機、地形與特效

| 設定檔 | 讀取入口 → 資料結構 | F3 可調整項目 | 使用章節 |
| --- | --- | --- | --- |
| [rendering.json](../../../assets/settings/rendering.json) | [RenderingSettingsLoader](../../../Source/Graphics/Settings/RenderingSettingsLoader.h) → `RenderingSettingsData`；outline 區塊由 [ObjectOutlineSettingsLoader](../../../Source/Scene/Definition/ObjectOutlineSettingsLoader.h) → `ObjectOutlineSettings`；lucian 區塊由 [LucianRenderingSettingsLoader](../../../Source/Object/Character/Lucian/Data/LucianRenderingSettingsLoader.h) → `LucianRenderingSettings` | Rendering 可調整陰影、Tone Mapping、Bloom、調色、FXAA 及各物件類型的描邊。Lucian Editor → Appearance 可調整 Face SDF 與 Alpha Dither | [6 繪圖](06_rendering.md) · [12.7 編輯](12_editor_debug.md) |
| [gameplay_camera.json](../../../assets/settings/gameplay_camera.json) | [GameplayCameraSettingsLoader::Load](../../../Source/Camera/GameplayCameraSettingsLoader.h) → `GameplayCameraSettings` | Scene Contents 的 Hit camera shake 與 Camera occlusion fade 分別調整命中震動和地面、地形、敵人三組淡化。Area Profile 在關卡設定調整 | [4.5、4.8 攝影機](04_camera.md) · [12.4 編輯](12_editor_debug.md) |
| [building_colliders.json](../../../assets/settings/building_colliders.json) | [StageBuildingCollisionLoader::Load](../../../Source/Object/Terrain/StageBuildingCollisionLoader.h) → 每個模型編號對應的 `std::vector<StageBuildingCollisionShape>` | 碰撞盒及斜坡定義直接編輯檔案。F3 調整的建築 Transform 寫在關卡設定 | [8.7 建築碰撞](08_collision_terrain.md) · [12.3 Inspector](12_editor_debug.md) |
| [footprints.json](../../../assets/settings/footprints.json) | [FootprintSettingsLoader::Load](../../../Source/Graphics/Passes/FootprintSettingsLoader.h) → `FootprintSettings` | F3 的 Footprints 可即時調整並儲存 depth、rimHeight、darken，也可重讀共用設定。關卡設定的 Sand terrain 控制單一關卡是否顯示足跡 | [6.9 沙地足跡](06_rendering.md) |
| [particles.json](../../../assets/settings/particles.json) | [ParticleEffectPresets::Load](../../../Source/Graphics/Particles/ParticleEffectPresets.h) → `ParticleEffectData`。F3 編輯稿使用 `ParticleEffectPresets::Document` | Scene Contents → Particle effects 可調發射、壽命、形狀、顏色、運動、繪製和循環，包括 Cross 與 TriPlane 的旋轉。發射器的增刪和排列直接編輯檔案 | [7.1～7.3、7.7 粒子](07_effects.md) |

## 13.4 UI、音效與場景流程

| 設定檔 | 讀取入口 → 資料結構 | F3 可調整項目 | 使用章節 |
| --- | --- | --- | --- |
| [action_hints.json](../../../assets/settings/action_hints.json) | [ActionHintsDataLoader::Load](../../../Source/UI/HUD/ActionHintsDataLoader.h) → `ActionHintsDefinition` | — | [10.1 動作派生提示](10_ui_audio_input.md) |
| [game_ui.json](../../../assets/settings/game_ui.json) | [GameUISettingsLoader::Load／Decode](../../../Source/UI/HUD/GameUISettingsLoader.h) → `GameUISettings` | Combat HUD 可調整 HP、鎖定框、反擊警告（`counterWarning`：白色貼圖與閃避／彈刀兩種顏色）、精準迴避、勝利與 Game Over | [10.1 HUD](10_ui_audio_input.md) · [12.10 Combat HUD](12_editor_debug.md#1210-combat-hud-調整與預覽) |
| [gamepad_icons.json](../../../assets/settings/gamepad_icons.json) | [GamepadIcons 內的 LoadGamepadIconDefinition](../../../Source/UI/Elements/GamepadIcons.cpp) → `GamepadIconDefinition` | — | [10.10 輸入提示](10_ui_audio_input.md#1010-ui-文字與輸入提示) |
| [ui_text.json](../../../assets/settings/ui_text.json) | [UiTextLoader::Load](../../../Source/UI/UiTextLoader.cpp) → `UiTextData` | —。語系文字與勝利、重試、回標題等操作提示在本檔設定，HUD 的版面仍在 `game_ui.json` 調整 | [9.1～9.3、9.7 場景 UI](09_scene_flow.md) · [10.10 輸入提示](10_ui_audio_input.md#1010-ui-文字與輸入提示) |
| [pause_menu.json](../../../assets/settings/pause_menu.json) | [PauseMenuDataLoader::Load](../../../Source/UI/Pause/PauseMenuDataLoader.cpp) → `PauseMenuDefinition` | — | [10.3、10.4 暫停選單與玩家偏好](10_ui_audio_input.md) |
| [sounds.json](../../../assets/settings/sounds.json) | [SoundDefinitionsLoader::Load](../../../Source/Audio/SoundDefinitionsLoader.cpp) → `std::vector<SoundDefinition>` | 音效定義直接編輯檔案。編輯動作事件等項目時可選擇已登錄的名稱 | [3.3 放電](03_enemies.md) · [10.5、10.6 音效](10_ui_audio_input.md) |
| [scene_flow.json](../../../assets/settings/scene_flow.json) | [SceneFlowLoader::Load](../../../Source/Scene/Flow/SceneFlowLoader.h) → `SceneFlowData` | —。含 Loading 圖集、`resultHoldSeconds` 與演出跳過的 `cutsceneSkip` 時間設定 | [9.1～9.3、9.7 場景流程](09_scene_flow.md) |
| [title_showcase_settings.json](../../../assets/settings/title_showcase_settings.json) | [TitleShowcaseSettingsLoader::Load](../../../Source/Scene/Scenes/TitleShowcaseSettingsLoader.h) → `TitleShowcaseSettings` | 沒有專用編輯畫面。展示中操作光源和配色只影響當下顯示 | [9.2 標題展示](09_scene_flow.md) |
| [victory.json](../../../assets/settings/victory.json) | [VictorySettingsLoader::Load](../../../Source/Scene/Stage/Flow/VictorySettingsLoader.cpp) → `VictorySettings` | 演出的鏡頭、動畫、音效及 skippable 直接編輯檔案。HUD 標題和版面在 `game_ui.json` 調整，操作提示在 `ui_text.json` | [9.7 勝利演出](09_scene_flow.md) |

## 13.5 關卡與本機設定

各關卡檔由 [SceneDefinitionLoader::Load／Decode](../../../Source/Scene/Definition/SceneDefinitionLoader.h) 讀入 `SceneDefinition`，內含 `SceneObjectDefinition`、`StageAreaDefinition`、鏡頭與光照 Profile。`AttackSettingsLoader::Read()` 和 `CameraInteractionSettingsLoader::Read()` 是供各讀取器呼叫的共用函式，負責處理攻擊及鏡頭互動欄位。這兩組欄位放在各自所屬的設定檔中。[攻擊設定](../../../Source/Collision/AttackSettingsLoader.h) · [鏡頭互動](../../../Source/Camera/CameraInteractionSettingsLoader.h)

| 設定檔 | 讀取入口 → 資料結構 | F3 可調整項目 | 使用章節 |
| --- | --- | --- | --- |
| [desert.json](../../../assets/stage/desert.json) | `SceneDefinitionLoader` → `SceneDefinition` | 物件、Area、Profile、霧與顯示效果等 | [6.8 繪圖](06_rendering.md) · [7.7 流沙](07_effects.md) · [8.8 高度圖地形](08_collision_terrain.md) |
| [sandglass_route.json](../../../assets/stage/sandglass_route.json) | `SceneDefinitionLoader` → `SceneDefinition` | 物件、平台圖集、純碰撞設定、Area、折線軌道、Profile、lightingBlendSeconds、顯示效果，以及 locks、cutscenes、doors。機關可由 F3 編輯。[機關流程](09_scene_flow.md#98-關卡機關與演出) | [9.4～9.6 關卡與 Area](09_scene_flow.md) · [12.3～12.4 編輯](12_editor_debug.md) |
| [sandglass_station.json](../../../assets/stage/sandglass_station.json) | `SceneDefinitionLoader` → `SceneDefinition` | 開啟關卡後可編輯物件、Area、Profile 與顯示效果等 | [9.4～9.6 關卡與 Area](09_scene_flow.md) · [12.3～12.4 編輯](12_editor_debug.md) |
| [title_showcase_stage.json](../../../assets/stage/title_showcase_stage.json) | `SceneDefinitionLoader` → `SceneDefinition` | 可作為關卡檔開啟並編輯配置。標題展示專屬演出直接編輯 `title_showcase_settings.json` | [9.2 標題展示](09_scene_flow.md) · [12.5 關卡編輯](12_editor_debug.md) |
| [v2_test.json](../../../assets/stage/v2_test.json) | `SceneDefinitionLoader` → `SceneDefinition` | 開啟關卡後可編輯物件、Area 與 Profile 等 | [9.4～9.6 關卡與 Area](09_scene_flow.md) · [12.5 關卡編輯](12_editor_debug.md) |
| `config/player_preferences.json` | [PlayerPreferences::Load](../../../Source/Core/Preferences/PlayerPreferences.h) → `PlayerPreferencesData` | 通常從暫停選單的 Options 調整。Scene Contents 的 Local display 也能調整視窗模式、解析度與 FPS 上限 | [10.4、10.9 玩家偏好與視窗](10_ui_audio_input.md) · [12 編輯與偵錯工具](12_editor_debug.md) |
| `config/debug.json` | [DebugManager::LoadSettings](../../../Source/Tools/Debug/DebugManager.cpp) → JSON 交給 DebugManager 與 `ImGui_ToolLayout` 套用 | 面板顯示、停靠與版面等本機設定 | [12.8 工具視窗](12_editor_debug.md) |

`railPaths` 以 ID 對應一組依序連接的世界座標，Rail Area 用 `stageAreas[].railPathId` 引用，讀入後由 `StageAreaController` 交給移動元件。如果未指定引用，Rail 使用自身的直線設定。固定角度鏡頭的位置轉向寫在 `camera.profiles` 下的 `positionYaw`。這兩組項目可在 Scene Contents 的 Area 或鏡頭 Profile 頁編輯。[9.6 移動模式](09_scene_flow.md#96-四種移動模式) · [4.1 鏡頭模式](04_camera.md#41-第三人稱鏡頭的兩種模式)

## 13.6 儲存與重讀

- `JsonFile::Save()` 先在目標檔旁建立暫存檔，寫完後用 `MoveFileExW()` 取代目標。F3 在儲存前會先做必要的驗證。局部編輯共用設定時，部分儲存流程使用 `LoadOrdered()` 保留原有欄位順序，只改相關欄位。[JsonFile.cpp](../../../Source/File/JsonFile.cpp)
- 關卡編輯器使用 [SceneDefinitionWriter](../../../Source/Tools/Editor/Scene/SceneDefinitionWriter.cpp) 將編輯稿轉成 JSON，再交給 `SceneDefinitionLoader::Decode()` 驗證。下一個安全的更新時點會套用差異。若中途失敗，先前已套用的變更會保留，失敗的項目會從編輯稿退回。遊玩中角色的姿勢及敵人的死亡狀態不會存成作者配置。背景、天空盒、風的發射設定等需要重建的項目須重新開啟關卡。[SceneEditor.cpp](../../../Source/Tools/Editor/Scene/SceneEditor.cpp) · [SceneDefinitionApplier.cpp](../../../Source/Scene/Definition/SceneDefinitionApplier.cpp)
- 按 Reload 會從磁碟重新讀取設定，失敗時會顯示錯誤。關卡和各組共用設定分開儲存。場景切換時保留的未儲存關卡草稿只存在當次執行的記憶體，按 Save 才寫入檔案。

| 設定 | 生效時機 |
| --- | --- |
| 關卡物件、Area、Profile | 在下一個安全的更新時點套用。需要重建的項目須重新開啟關卡 |
| Lucian 的 Actions、Animations | 按 Apply 或 Save，須在角色存活且接地時套用 |
| Lucian 的 Body、殘像播放設定、無人機子彈的鏡頭設定 | 編輯時可即時套用，按 Save 寫入檔案 |
| Lucian 的 Combat、Foot IK 共用值、Camera framing | 儲存後重啟關卡 |
| 敵人設定、敵人動畫、彈幕配置 | 儲存後重啟關卡 |
| 敵方子彈外觀 | 儲存時套用。彈幕配置在建立敵人時讀取 |
| 繪圖、Gameplay Camera、Hit stop、Combat HUD | 編輯中可在執行畫面確認 |
| 粒子 | 發射器的變更會套用給用同一設定建立的發射器，已發射的粒子會保留。Reload 會清除畫面上的粒子。既有特效的發射器組成或循環變更須重啟關卡。同一路徑的貼圖或模型被替換時，須重啟遊戲 |

相關操作見[第 12 章 編輯與偵錯工具](12_editor_debug.md)。
