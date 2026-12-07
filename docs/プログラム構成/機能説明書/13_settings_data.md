# 第 13 章　設定資料與讀取

## 13.1 JSON 讀取與驗證

- `AssetPath::ResolveFilePath()` 以執行檔的位置為基準解析路徑。指定 `SSS_ASSET_ROOT` 可變更 `assets/` 的參照位置，`config/` 放在執行檔旁。[AssetPath.cpp](../../../Source/File/AssetPath.cpp)
- `JsonData::LoadAsset()` 讀取檔案，各讀取器依用途檢查格式版本、允許與必填的項目，以及資料型別。可省略的項目和共用預設值依各檔案規則處理。[JsonData.cpp](../../../Source/File/JsonData.cpp)
- 數值範圍由 `ReadPositive()`、`ReadNonNegative()` 等函式檢查。起訖順序、參照其他設定等條件交由各讀取器驗證。錯誤訊息會指出檔案及欄位路徑。
- 繪圖設定先檢查共用版本與頂層鍵，再驗證當前要求讀取的區塊。全域繪圖、外輪廓與 Lucian 外觀各自驗證。F3 Rendering 的儲存與重讀會一併處理全域繪圖與外輪廓，Lucian 外觀由 Appearance 分頁另外操作。一個區塊的值無效時，其他有效區塊仍可讀取。F3 儲存前會依序驗證原始文件與改寫後的候選文件，兩次都包含所有區塊。[RenderingSettingsLoader.cpp](../../../Source/Graphics/Settings/RenderingSettingsLoader.cpp)
- 驗證失敗時由使用方決定如何處理。無效的關卡不會開始。起動時若全域繪圖設定讀取失敗，採用中性設定繼續執行。足跡設定讀取失敗則停用足跡。本機設定與重讀失敗的處理依各項設定而定。

## 13.2 角色、戰鬥與動畫

在 F3 的 Lucian Editor 可編輯角色動作、動畫、轉場和外觀。動作階段控制動畫的播放方式，Animations 分頁管理動畫素材，兩個動畫之間怎麼接續則在 Animation blends 編輯。敵人的動作、動畫與彈幕由各自的編輯入口調整。 [Lucian 編輯](12_editor_debug.md#126-lucian-的動作與動畫編輯) · [敵人與子彈編輯](12_editor_debug.md#127-敵人子彈與渲染設定)

## 13.3 繪圖、攝影機、地形與特效

F3 的 Rendering 用於跨關卡共用的繪圖效果，角色外觀由 Lucian Editor 的 Appearance 編輯。每個 Area 使用的鏡頭 Profile 在關卡編輯器選擇，命中震動和遮擋淡化可在 Scene Contents 調整。 [繪圖與敵彈編輯](12_editor_debug.md#127-敵人子彈與渲染設定) · [Area 編輯](12_editor_debug.md#124-area-與鏡頭光照-profile)

同一個粒子發射器可被多種特效共用。F3 的 Particle effects 會標示共用發射器，編輯時可直接試播。足跡外觀可在 Footprints 即時預覽及儲存，每關是否顯示足跡由關卡編輯器控制。 [粒子試播](07_effects.md#73-粒子的繪製) · [足跡編輯](12_editor_debug.md#1211-機關與足跡編輯)

## 13.4 UI、音效與場景流程

F3 的 Combat HUD 可調整外觀並試播警示等效果。遊戲中顯示的按鍵提示會依目前的輸入裝置更新。音效先登錄再供遊戲使用，例如編輯動作事件時可選擇已登錄的音效。關卡載入、演出跳過與勝敗切換由場景流程管理。 [HUD 編輯](12_editor_debug.md#1210-combat-hud-調整與預覽) · [輸入與音效](10_ui_audio_input.md) · [場景流程](09_scene_flow.md)

## 13.5 關卡與本機設定

關卡讀取器將物件、Area、鏡頭、光照與機關配置交給場景建立流程。F3 開啟關卡後，可選取並編輯配置，儲存時寫回該關卡。玩家偏好從暫停選單的 Options 調整，Debug 視窗的版面也各自保存在本機。 [關卡載入](09_scene_flow.md#94-關卡-json-的載入與建立) · [玩家偏好](10_ui_audio_input.md#104-玩家偏好設定) · [Debug 視窗](12_editor_debug.md#128-f3-工具視窗與-f2-gizmos)

關卡的機關條件、動作、門的初始配置與演出步驟一起存進關卡 JSON。遊玩時累積的擊倒紀錄、已觸發的機關和已打開的門位置屬於這次遊玩。重新開啟關卡時，遊戲會從儲存的配置建立新的狀態。 [F3 機關設定](12_editor_debug.md#1211-機關與足跡編輯)

## 13.6 儲存與重讀

- `JsonFile::Save()` 先在目標檔旁建立暫存檔，寫完後用 `MoveFileExW()` 取代目標。F3 在儲存前會先做必要的驗證。局部編輯共用設定時，部分儲存流程使用 `LoadOrdered()` 保留原有欄位順序，只改相關欄位。[JsonFile.cpp](../../../Source/File/JsonFile.cpp)
- 關卡編輯器使用 [SceneDefinitionWriter](../../../Source/Tools/Editor/Scene/SceneDefinitionWriter.cpp) 將編輯稿轉成 JSON，再交給 `SceneDefinitionLoader::Decode()` 驗證。下一個安全的更新時點會套用差異。若中途失敗，先前已套用的變更會保留，失敗的項目會從編輯稿退回。遊玩中角色的姿勢及敵人的死亡狀態不會存成作者配置。背景、天空盒、風的發射設定等需要重建的項目須重新開啟關卡。[SceneEditor.cpp](../../../Source/Tools/Editor/Scene/SceneEditor.cpp) · [SceneDefinitionApplier.cpp](../../../Source/Scene/Definition/SceneDefinitionApplier.cpp)
- 按 Reload 會從磁碟重新讀取設定，失敗時會顯示錯誤。關卡和各組共用設定分開儲存。場景切換時保留的未儲存關卡草稿只存在當次執行的記憶體，按 Save 才寫入檔案。

| 設定 | 生效時機 |
| --- | --- |
| 關卡物件、Area、Profile | 在下一個安全的更新時點套用。需要重建的項目須重新開啟關卡 |
| Lucian 的 Actions、Animations | 按 Apply 或 Save，須在角色存活且接地時套用 |
| Lucian 的 Secondary Motion（含奔跑側傾）、殘像播放設定、無人機子彈的鏡頭設定 | 編輯時可即時套用，按 Save 寫入檔案 |
| Lucian 的 Combat、Foot IK 共用值、Camera framing | 儲存後重啟關卡 |
| 敵人設定、敵人動畫、彈幕配置 | 儲存後重啟關卡 |
| 敵方子彈外觀 | 儲存時套用。彈幕配置在建立敵人時讀取 |
| 繪圖、Gameplay Camera、Hit stop、Combat HUD | 編輯中可在執行畫面確認 |
| 粒子 | 發射器的變更會套用給用同一設定建立的發射器，已發射的粒子會保留。Reload 會清除畫面上的粒子。既有特效的發射器組成或循環變更須重啟關卡。同一路徑的貼圖或模型被替換時，須重啟遊戲 |

相關操作見[第 12 章 編輯與偵錯工具](12_editor_debug.md)。
