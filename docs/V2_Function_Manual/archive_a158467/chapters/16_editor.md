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

