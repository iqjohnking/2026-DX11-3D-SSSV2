# 第 12 章　編輯與偵錯工具

全部只存在於 Debug 版，Release 不包含。三個開關各自獨立：**F1** 進出關卡編輯模式、**F2** 開關 3D 輔助線（Gizmos）、**F3** 開關工具視窗。

F3 的編輯稿依各項設定的時機生效。要寫入檔案時按 Save。儲存與重讀的共用規則見[第 13 章](13_settings_data.md)。

## 12.1 F1 編輯模式

進入後世界暫停、玩家操作停用，鏡頭變成可自由移動的編輯鏡頭；離開時還原原本的視角。可以勾選「Simulate world」（或按 F5）讓世界在編輯模式中繼續跑；暫停時按 F6 或「Step frame」前進一幀。

- **使用技巧**：切換時保存原本的鏡頭與控制器，建立自由鏡頭控制器（和 Photo Mode 共用元件）。
- **限制**：讀取中、暫停選單、Photo Mode、勝利與 Game Over 期間不能進入。
- **實作**：[Game.cpp](../../../Source/Core/Game.cpp)、[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)

## 12.2 選取、新增與擺放物件

在 Scene Contents 中可搜尋並選取物件或 Area，Inspector 顯示選取項目的設定。F1 編輯模式下，可從頂欄用 Pick: Object／Pick: Area 切換滑鼠點選的對象。可新增地形、敵人、Goal、建築，複製或刪除既有物件。在 Pick: Object 模式下，點擊物件本體會選取物件，物件原點會顯示移動 Gizmo。拖紅色 X、綠色 Y 或藍色 Z 箭頭可沿單軸移動。拖 XY、XZ 或 YZ 方框可沿該平面移動。拖曳中以線框預覽，放開左鍵才套用，按 Esc 可取消。X、Z 方向支援格點吸附。

- **使用技巧**：**螢幕射線點選（Ray Picking）**——把滑鼠座標用 ViewProjection 的反矩陣還原成近、遠平面上的兩點得到射線，和物件碰撞體（**AABB／OBB 等**）或 Area 的範圍求交，取最近的；擺放位置是射線與水平基準面的交點；格點吸附是把 X、Z 四捨五入到格距。
- **限制**：以碰撞體點選，不是模型的三角形。當視角幾乎沿軸方向或貼近平面時，該把手會隱藏，可轉動編輯鏡頭再操作。不能新增第二個玩家，玩家也不能刪除。
- **實作**：[ScenePlacementTool.cpp](../../../Source/Tools/Editor/Scene/ScenePlacementTool.cpp)、[SceneEditor.cpp](../../../Source/Tools/Editor/Scene/SceneEditor.cpp)、[ImGui_SceneEditor.cpp](../../../Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp)

## 12.3 Inspector：物件屬性

編輯選取物件的位置、旋轉、縮放、尺寸（依形狀不同）、啟用狀態、染色，以及和鏡頭的互動（是否擋鏡頭、遮住玩家時是否淡化、近遠距離淡出）。建築可調整 X、Y、Z 軸旋轉，模型、碰撞盒與斜坡會一起旋轉。用擺放工具移動建築時，底部貼地偏移會依旋轉後的模型範圍計算。 [擺放工具](../../../Source/Tools/Editor/Scene/ScenePlacementTool.cpp)

- **限制**：其他物件仍沿用各自的旋轉限制。描邊是「每種物件類型」共用的設定。
- **實作**：[ImGui_Transform.cpp](../../../Source/Tools/Editor/Scene/ImGui_Transform.cpp)、[ImGui_SceneEditor.cpp](../../../Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp)

選取平台後，可在 Inspector 切換 `Collision only`。會繪製的平台可分別選擇頂面和側面的圖集範圍，並用 `Units per cell` 調整紋理重複的尺度。[圖集繪製](06_rendering.md#platform-atlas) · [純碰撞平台](08_collision_terrain.md#89-純碰撞平台)

- **設定**：`objects[].properties.collisionOnly`、`objects[].properties.platformAtlas.top`、`sides`、`unitsPerCell`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)

## 12.4 Area 與鏡頭、光照 Profile

新增、複製、刪除 Area，設定範圍、優先順位、移動模式，以及要引用哪個鏡頭 Profile 與光照 Profile。Profile 本身也在這裡編輯：鏡頭模式、FOV、Camera Arm、避障；環境光、方向光、身體與臉的 Toon。光照漸變時間可在關卡設定調整，也可由個別 Area 覆寫。

- **使用技巧**：光源方向可以用「方位角 + 仰角」或 XYZ 向量兩種方式編輯，兩者互相換算保持一致。
- **實作**：[ImGui_AreaSettings.cpp](../../../Source/Tools/Editor/Scene/ImGui_AreaSettings.cpp)、[SceneEditor.cpp](../../../Source/Tools/Editor/Scene/SceneEditor.cpp)

SideAxis 啟用水平輸入後，左右輸入會直接對應 Area 的移動軸。Rail 可沿直線，也可在 Rail path 選擇或新建折線，逐點編輯座標。多個 Area 選同一路徑時，會共用這組點。[移動模式](09_scene_flow.md#96-四種移動模式)

F1 編輯模式下，可對折線的中間轉角按 `Round corner`，在場景拖動 `In`、`Out` 把手，或在 Inspector 調整入彎、出彎距離。`Apply rounded corner` 會把這個轉角轉成一組路徑點，套用到共用該路徑的 Area。套用前可取消，套用後可逐點編輯。按 Save 才寫入關卡檔。[圓角工具](../../../Source/Tools/Editor/Scene/SceneRailCornerTool.cpp)

- **設定**：`stageAreas[].movementSettings.enableSideAxisHorizontalInput`、`stageAreas[].railPathId`、`railPaths`、`camera.profiles`、`lighting.profiles`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)

## 12.5 存檔、安全套用與各設定的生效時機

可以新建、開啟、儲存和另存關卡。從編輯畫面執行會捨棄當前修改的檔案操作，或另存時覆寫既有檔案，會先要求確認。遊戲自行切換場景時，未儲存的關卡編輯稿會留在記憶體。重新開啟原檔可接續編輯，未命名的草稿則用 Restore unsaved new stage 取回。

- **使用技巧**：遊玩中造成的角色位置變化或敵人死亡，不會寫回關卡編輯稿。
- **設定**：`objects`、`stageAreas`、`camera.profiles`、`lighting.profiles`（`assets/stage/*.json`）。[儲存、重讀與生效時機](13_settings_data.md#136-儲存與重讀)
- **限制**：沒有 Undo／Redo。可以從關卡清單選擇檔案，也可以輸入路徑。
- **實作**：[場景編輯器](../../../Source/Tools/Editor/Scene/SceneEditor.cpp) · [F3 檔案操作](../../../Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp)

## 12.6 Lucian 的動作與動畫編輯

從 Windows 選單開啟 Lucian Editor。Combat 與 Appearance 可直接編輯共用設定，其他分頁需要目前關卡有 Lucian，供預覽或即時套用。

- **Combat** 調整體力、移動、Foot IK 與精準迴避等。
- **Appearance** 調整 Face SDF、Alpha Dither 與無人機子彈的距離淡化。
- **Afterimage** 調整精準迴避的殘像外觀與播放。
- **Actions**：每個動作的速度、加減速、轉向、跳躍初速、閃避曲線；各階段的動畫、播放速度與區間、前進距離；蓄力等級；接續規則（輸入、目標、窗口、緩衝、長按，可調順序）；事件（判定開關、音效、粒子）。用不到的欄位會變灰。
- **Animations**：素材檔名、是否循環、每個動畫的 Foot IK 開關。
- **Animation blends**：選一組「來源 → 目標」，設定起始方式、混合秒數、曲線，並可即時預覽、拖動時間軸。
- **Body**：耳朵彈簧、裙子兩套方案的參數、腿部碰撞半徑。

- **使用技巧**：音效與特效名稱從實際資料檔讀成下拉清單，不用手打；動畫預覽只推進姿勢，不會觸發戰鬥事件。
- **限制**：只能調整既有的動作與階段，不能新增動作或階段。
- **實作**：[ImGui_LucianSettings.cpp](../../../Source/Tools/Editor/Character/ImGui_LucianSettings.cpp)、[ImGui_LucianAnimationEditor.cpp](../../../Source/Tools/Editor/Character/ImGui_LucianAnimationEditor.cpp)

- **設定**：`actions`、`freeTransitions`、`earSpring`、`skirt`、`drone.shooting.cameraInteraction`（`lucian.json`）。`lucian`（`rendering.json`）。`animations`（`lucian_animations.json`）。轉場的 `blendSeconds`、`startMode`、`earlySeconds`、`curve`（`lucian_animation_transitions.json`）。[第 13 章](13_settings_data.md)

## 12.7 敵人、子彈與渲染設定

- 兩種敵人的體力、移動、受擊反應，近戰的繞障與放電、遠距離的射擊參數。
- 敵人動畫與事件；彈幕的波數、發數、扇形角度、瞄準方式；子彈外觀。
- Scene Contents 的 Rendering 可調整陰影、Tone Mapping、Bloom、調色、FXAA 和各物件類型的描邊。全域繪圖和描邊用同一組 Save／Reload。Lucian 的外觀在 [Lucian Editor](#126-lucian-的動作與動畫編輯) 調整。

- **實作**：[ImGui_CombatSettings.cpp](../../../Source/Tools/Editor/Character/ImGui_CombatSettings.cpp)、[ImGui_LucianRenderingSettings.cpp](../../../Source/Tools/Editor/Rendering/ImGui_LucianRenderingSettings.cpp)、[ImGui_SceneEditor.cpp](../../../Source/Tools/Editor/Scene/ImGui_SceneEditor.cpp)

- **設定**：`actions`、`electricAttack`、`shooting`（`enemy_robot.json`、`enemy_robot_ranged.json`）。`animations`（`enemy_robot_animations.json`）。`patterns`（`bullet_patterns.json`）。`styles`（`bullet_styles.json`）。`shadow`、`toneMapping`、`bloom`、`colorGrading`、`fxaa`、`outline`（`rendering.json`）。[第 13 章](13_settings_data.md)

## 12.8 F3 工具視窗與 F2 Gizmos

頂欄可切換 F1 編輯模式和 F3 工具，Windows 選單可開關個別面板或重設版面。F3 面板支援停靠、合併分頁並記住版面。F2 可顯示碰撞體、Trigger、Area 範圍、軌道、選取標示、Foot IK 和模型頂點法線等。碰撞體及 Trigger 可在 Collider / Trigger owners 按持有物件的類型過濾。選取 Area 時也能查看它的邊界和關聯軌道，軌道的起、終點有各自的標記。

- **使用技巧**：Dear ImGui 的 Docking；碰撞線框把形狀轉成世界線段再投影到螢幕；法線顯示用 **Geometry Shader** 從每個頂點生出一條線段；Foot IK 顯示的是求解時實際記錄的資料，不是另外重算。
- **設定**：`visible`、`toolLayoutVersion`、`toolLayout`、`toolWindows`（`config/debug.json`）。[第 13 章](13_settings_data.md)
- Gizmos 的分類不會儲存。
- **實作**：[DebugManager.cpp](../../../Source/Tools/Debug/DebugManager.cpp)、[ImGui_ToolLayout.cpp](../../../Source/Tools/ImGui_ToolLayout.cpp)、[ImGui_Gizmos.cpp](../../../Source/Tools/Debug/Gizmos/ImGui_Gizmos.cpp)

## 12.9 執行狀態、效能與測試快捷鍵

- 面板顯示目前鏡頭與光照的實際數值、作用中的 Area 與 Profile，可一鍵跳到對應的編輯頁。
- 選取物件時顯示位置、體力；Lucian 另顯示是否接地、速度、動畫進度。
- Performance 顯示 FPS、幀時間、CPU 更新與繪製時間、Present 等待時間、解析度、顯示卡名稱。Connected controllers 區也顯示已連線手把的名稱、廠商 ID 與產品 ID。
- **F 鍵配置**：F1～F4 是顯示開關（F4 保留），F5～F7 是時間與流程，F9 是會改變結果的操作；F10（Windows 選單鍵）與 F12（偵錯器中斷鍵）不使用，F11 是全螢幕（Release 也有）。
- **F5**：編輯模式中切換世界暫停／繼續（等同「Simulate world」）。
- **F6**：編輯模式暫停時，讓世界前進一幀（固定 1/60 秒）；也可按「Step frame」。
- **F7**：切到下一個場景（TITLE → 標題展示 → GAME → RESULT → TITLE）；在標題展示與遊戲中有效。
- **F9**：讓玩家立即死亡（測試死亡流程）。

- **限制**：效能數字是 CPU 端的分段計時，沒有 GPU 各 pass 的耗時。另有 Assimp 模型報告輸出功能，預設關閉、目前沒有使用。
- **實作**：[ImGui_CameraDebug.cpp](../../../Source/Tools/Debug/ImGui_CameraDebug.cpp)、[ImGui_Performance.cpp](../../../Source/Tools/Debug/ImGui_Performance.cpp)、[Game.cpp](../../../Source/Core/Game.cpp)、[SceneManager.cpp](../../../Source/Scene/SceneManager.cpp)

- **Depth View**：F3 的 Depth 面板會用明暗顯示場景深度，可調整顯示距離上限。[Depth View](../../../Source/Tools/Debug/ImGui_DepthView.cpp) · [深度 Shader](../../../shader/DepthViewPS.hlsl)

## 12.10 Combat HUD 調整與預覽

F3 的 UI 面板中，Combat HUD 可調整 HP、鎖定框、近戰警示、精準迴避、勝利和 Game Over 的外觀。Preview 不會改變實際體力或戰鬥結果，可以指定 HP、鎖定動畫的進度，或試播近戰警示。

- **設定**：`health`、`lockOn`、`counterWarning`、`justEvade`、`victory`、`gameOver`（`game_ui.json`）。[第 13 章](13_settings_data.md)
- **實作**：[Combat HUD 編輯器](../../../Source/Tools/Editor/ImGui_CombatHUD.cpp) · [HUD 繪製](../../../Source/UI/HUD/GameUIManager.cpp)

## 12.11 機關與足跡編輯

- **機關**：Scene Contents 的 Locks、Cutscenes、Doors 可選取並在 Inspector 編輯。用 Add lock、Add cutscene 新增鎖與演出。要新增門，先選取平台，再按 Inspector 的 Make this a door。門與演出可指定等待哪把鎖，演出的 Unlock 步驟可指定要解開的另一把鎖。
- **套用與儲存**：修改先通過關卡資料驗證，再在可更新機關的時點重建。相同 ID 的鎖保留已解開狀態，正在開啟的門會先走到終點。按關卡的 Save 才寫入關卡 JSON。[機關流程](09_scene_flow.md#98-關卡機關與演出)
- **足跡**：Scene Contents 的 Footprints 可即時調整 Dent depth、Rim height、Dent darken。Save 將這三項寫入共用的 footprints.json，Reload 從檔案重新讀取共用設定。單一關卡是否顯示足跡在 Stage settings 的 Sand terrain 調整。[足跡設定](13_settings_data.md#133-繪圖攝影機地形與特效)
