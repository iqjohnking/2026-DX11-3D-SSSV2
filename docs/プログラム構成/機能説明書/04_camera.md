# 第 4 章　攝影機

鏡頭在角色移動與碰撞都結束後才更新。每幀順序是：讀輸入 → 決定角度 → 鎖定構圖 → Camera Arm 跟隨與避障 → 視線混合 → 遮擋物淡化；命中震動只在繪製時套用。鏡頭用實時間更新，慢動作不會拖慢視角操作。

每個關卡的鏡頭設定寫在關卡 JSON 的 `camera.profiles`，由 Area 選用；跨關卡共用的震動與遮擋設定在 [gameplay_camera.json](../../../assets/settings/gameplay_camera.json)。

## 4.1 第三人稱鏡頭的兩種模式

Orbit 模式讓鏡頭繞著角色轉；FixedAngle 模式固定視角，只跟著角色平移，用在側視或固定構圖的區域。切換 Profile 時 FOV 會平滑過渡。

- **使用技巧**：球面座標（yaw、pitch、臂長）決定鏡頭位置；控制器模式（Gameplay／Free／Victory 各一個 Controller，由 `CameraManager` 切換）；玩家以 `weak_ptr` 觀察。
- **設定**：`camera.profiles` 的 mode、fieldOfViewDegrees、yawDegrees、pitchDegrees、angleSmoothSpeed。
- **實作**：[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)、[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

## 4.2 視角操作

滑鼠、IJKL、右搖桿都能轉視角。感度與 X／Y 反轉分成「關卡作者設定」與「玩家偏好」兩層。俯仰角有上下限。按復位鍵會解除鎖定並把鏡頭轉到角色背後。

- **使用技巧**：滑鼠位移是「本幀距離」所以不乘 deltaTime，搖桿是「持續方向」所以要乘 deltaTime；pitch 用 clamp 限制，避免鏡頭翻過頭頂。
- **設定**：Profile 的 yawSpeedDegrees、pitchSpeedDegrees、mouseRadiansPerPixel、minPitchDegrees、maxPitchDegrees、invertX、invertY；玩家偏好在 `config/player_preferences.json`。
- **限制**：作者層與玩家層的反轉會相乘，兩層都反轉等於沒反轉。FixedAngle 區域復位後仍是固定角度。
- **實作**：[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

## 4.3 Camera Arm 的跟隨

鏡頭位置 = 角色身上的支點 + 偏移 − 視線方向 × 臂長。鏡頭不是硬綁在角色上，而是延遲追上去。可以另外開啟 Focus Radius：角色在小範圍內移動時鏡頭不跟，停下後慢慢回中。

- **使用技巧**：Spring Arm（彈簧臂）；指數平滑 `1 - exp(-speed × dt)`，不受幀率影響；Focus Radius 是空間上的 dead zone（半徑內保留偏差，再以 `pow(1 - centering, dt)` 衰減回中）。
- **設定**：Profile 的 `arm`（length、targetOffset、socketOffset、positionLagSpeed、focusRadius、focusCentering）。
- **實作**：[CameraArm.cpp](../../../Source/Camera/CameraArm.cpp)

## 4.4 鏡頭避障

從角色支點往鏡頭的理想位置拉一條線，中間碰到東西就把鏡頭拉近到障礙物前面；障礙離開後再慢慢拉回原本的距離。每個物件可以單獨設定要不要擋鏡頭。

- **使用技巧**：**射線（線段）檢測 + Bounding Box**——以「支點 → 臂端」的線段，對場景物件的碰撞體逐一求交：建築與平台用 **AABB／OBB（包圍盒）**，另外支援 Quad、圓柱、斜坡、球、膠囊；取最小的交點比例 `hitT`，臂長 = 線段長 × hitT − 留白。遇障立即縮短（不補間，避免穿牆），離障才用指數補間恢復。
- **設定**：Profile 的 `arm.collisionEnabled`、`collisionMargin`、`recoverSpeed`；各物件的 `cameraInteraction` 阻擋開關。
- **限制**：2D 移動模式（SideAxis／TopDown2D）一律不避障，不管 `collisionEnabled`，臂長固定為區域設定值；牆或物件擋在中間時鏡頭不會拉近，可能直接擋住畫面。只打一條沒有厚度的線，不是球體掃掠，鏡頭近裁切面的四個角仍可能碰到牆。敵人或子彈包住線段起點時會被略過，避免鏡頭縮到角色身上。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)（`RaycastCameraBlock`）、[CameraArm.cpp](../../../Source/Camera/CameraArm.cpp)

## 4.5 遮住玩家的物件半透明化

擋在鏡頭與玩家之間的物件會變半透明，離開後恢復。這只改物件的顯示，不移動鏡頭，和 4.4 是互相配合的兩件事。

- **使用技巧**：**三條射線**——從鏡頭分別射向玩家 Body 膠囊的上端、中心、下端，任何一條打到物件的碰撞體（同樣是 AABB／OBB 等）就算遮擋；不透明度以指數補間追向目標值，淡出與恢復用不同速率；半透明用 **Alpha Dither** 呈現（見 6.3），不需要半透明排序。
- **設定**：`gameplay_camera.json` 的 `occlusion`（opacity、fadeRatePerSecond、restoreRatePerSecond）；各物件的遮擋淡化開關。
- **限制**：三條線只是近似，蓋不住玩家整個輪廓。Photo Mode、編輯鏡頭或玩家死亡時不做遮擋判定。
- **實作**：[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)（`UpdateOcclusion`）、[CameraInteractionState.h](../../../Source/Camera/CameraInteractionState.h)

## 4.6 Look Ahead 與移動時自動轉向

LookAhead 輸入模式下，視角輸入不轉鏡頭，而是把注視點往輸入方向偏移，放開就回中。另外，玩家偏好開啟「視線移動基準」時，角色移動且沒有手動轉視角，鏡頭會自動慢慢轉向。

- **使用技巧**：輸入映射成「絕對偏移量」而不是累加；偏移以指數平滑；手動輸入永遠優先於自動轉向。
- **設定**：Profile 的 lookAheadMaxOffset、lookAheadSmoothSpeed、lookAheadSpace（WorldXZ／CameraLocal）。
- **實作**：[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

## 4.7 鎖定時的構圖

鎖定敵人後，鏡頭繞著主角轉向敵人的方向。近距離看向兩人的中點，距離拉遠時以 SmoothStep 把注視點移向敵人，鏡頭臂也隨距離拉長。臂長只在執行時覆蓋，仍套用 4.4 的避障。解除鎖定時，視線以獨立的解鎖速率平滑回到主角。

- **大角度繞行加速**。主角越過敵人時，鏡頭臂的水平目標角度可能大幅改變。鏡頭沿最短角差繞行。預設在 45° 以內維持基礎速率，超過後逐步加速，180° 時最高為基礎速率的兩倍。
- **同側偏移的視線補正**。當主角和敵人都在鏡頭前方，且一起偏向畫面同一側時，水平視線會額外加快，朝更靠近畫面中心的那一方追蹤。畫面中心回到兩人之間時，額外補正停止。
- **設定**。在 `lucian.json` 的 `lockOn.framing` 調整 `armYawSpeed`、`armYawBoostStartDegrees`、`armYawBoostRatePerSecond` 和 `lockLookRecenterRatePerSecond`。Debug 版可在 F3 的 **Camera framing** 調整，儲存後重啟關卡套用。距離、臂長及一般視線混合也在同一組設定。 [Lucian 設定](../../../assets/settings/lucian.json)
- **適用範圍**。Free3D + Orbit。補正只調整水平視線，雙方能否同時入鏡仍取決於相機位置與視野。
- **實作**。[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

## 4.8 命中震動

中擊與重擊命中時鏡頭震動，強度與時間依攻擊強度設定。

- **使用技巧**：只偏移「繪製用鏡頭」的注視點（沿右、上方向畫衰減的圓），原始鏡頭不動，所以移動基準、跟隨與無人機瞄準都不受震動影響。
- **設定**：`gameplay_camera.json` 的 `hitShake`（amplitudeDegrees、durationSeconds、cycles）。
- **限制**：輕擊不震動。Photo Mode、編輯與勝利鏡頭會清除震動。
- **實作**：[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)（`GetRenderCamera`）
