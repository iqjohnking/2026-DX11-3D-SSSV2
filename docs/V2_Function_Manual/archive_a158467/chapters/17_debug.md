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
