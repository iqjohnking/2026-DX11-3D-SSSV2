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

