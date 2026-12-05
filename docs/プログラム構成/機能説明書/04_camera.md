# 第 4 章　攝影機

鏡頭在角色移動與碰撞都結束後才更新。每幀順序是：讀輸入 → 決定角度 → 鎖定構圖 → 鏡頭臂跟隨與避障 → 視線混合 → 遮擋物淡化。命中震動只在繪製時套用。各手法的名稱和簡介見章末的[鏡頭手法小辭典](#410-鏡頭手法小辭典)。鏡頭用實時間更新，慢動作不會拖慢視角操作。

每個關卡的鏡頭設定寫在關卡 JSON 的 `camera.profiles`，由 Area 選用；跨關卡共用的震動與遮擋設定在 [gameplay_camera.json](../../../assets/settings/gameplay_camera.json)。

## 4.1 第三人稱鏡頭的兩種模式

Orbit 模式 (環繞鏡頭) 讓鏡頭繞著角色轉。FixedAngle 模式 (固定角度鏡頭) 以設定角度跟著角色平移，用在側視或固定構圖的區域。也可指定一段水平區間，以角色在起點與終點之間的位置，平滑調整 yaw。切換 Profile (鏡頭設定組) 時，FOV (視野角) 會平滑過渡。

- **使用技巧**。以球面座標 (用 yaw 水平角、pitch 俯仰角與臂長表示相對於支點的位置) 決定鏡頭位置。Gameplay／Free／Victory 各有一個控制器，由 `CameraManager` 切換。玩家以 `weak_ptr` 觀察。
- **設定**：`camera.profiles`、`mode`、`inputMode`、`fieldOfViewDegrees`、`yawDegrees`、`pitchDegrees`、`angleSmoothSpeed`、`positionYaw.start`、`positionYaw.end`、`positionYaw.endYawDegrees`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **實作**：[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)、[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

## 4.2 視角操作

滑鼠、IJKL、右搖桿都能轉視角。感度與 X／Y 反轉分成「關卡作者設定」與「玩家偏好」兩層。俯仰角有上下限 (Pitch Clamp，限制上下看可轉的角度)。按復位鍵會解除鎖定並把鏡頭轉到角色背後 (Camera Reset，視角復位)。

- **使用技巧**。滑鼠使用相對位移輸入 (每幀累積的移動量)，搖桿使用角速度輸入 (按住時持續轉動)。搖桿的角速度乘上 deltaTime (本幀經過時間) 後才累加角度。多幀的視角復位採 SmoothStep (起步和收尾較慢的過渡曲線)。
- **設定**：`camera.profiles` 下的 `yawSpeedDegrees`、`pitchSpeedDegrees`、`mouseRadiansPerPixel`、`minPitchDegrees`、`maxPitchDegrees`、`invertX`、`invertY`（`assets/stage/*.json`）。`lookSensitivity`、`mouseSensitivity`、`invertLookX`、`invertLookY`、`invertMouseX`、`invertMouseY`（`config/player_preferences.json`）。[第 13 章](13_settings_data.md)
- **限制**：作者層與玩家層的反轉會相乘，兩層都反轉等於沒反轉。FixedAngle 區域復位後仍是固定角度。
- **實作**：[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

## 4.3 Camera Arm 的跟隨

鏡頭臂 (Camera Arm 或 Spring Arm) 從角色身上的支點向後伸出，把鏡頭放在臂端。鏡頭位置 = 角色身上的支點 + 偏移 − 視線方向 × 臂長。位置延遲跟隨 (Camera Lag) 讓臂端逐步追上目標位置。開啟 Focus Radius (空間死區，Camera Dead Zone) 後，支點與角色之間可以保留小範圍的距離。啟用平滑回中 (Smooth Recentering) 時，這段距離會逐步縮小，角色停下後最容易看出回中效果。

- **使用技巧**。位置跟隨以指數平滑 (Exponential Smoothing) 計算每幀追近的比例 `1 - exp(-speed × dt)`。開啟空間死區時，以 `pow(1 - centering, dt)` 衰減支點偏差，並將最大偏差限制在 `focusRadius`。 `focusCentering` 為 0 時，範圍內的移動可留在原支點。
- **鏡頭回正**：目標固定為按下當下角色背後的方向，回正中不再追蹤角色朝向（移動方向以鏡頭為基準，追蹤會越轉越多）。回正期間，鏡頭臂直接沿當幀的回正角度繞支點轉動。支點的位移與臂長變化仍可平滑，讓旋轉時的臂端沿圓弧移動。
- **設定**：`camera.profiles.*.arm`、`length`、`targetOffset`、`socketOffset`、`positionLagSpeed`、`focusRadius`、`focusCentering`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **實作**：[CameraArm.cpp](../../../Source/Camera/CameraArm.cpp)

## 4.4 鏡頭避障

從角色支點往鏡頭的理想位置拉一條線，中間碰到東西就把鏡頭拉近到障礙物前面；障礙離開後再慢慢拉回原本的距離。每個物件可以單獨設定要不要擋鏡頭。

- **使用技巧**。用射線檢測 (Raycast，此處只檢查支點到臂端的線段) 對場景碰撞體求交。建築與平台使用包圍盒 (Bounding Box，AABB 與世界軸對齊，OBB 可隨物件旋轉)，另外支援 Quad (四邊形)、圓柱、斜坡、球與膠囊。取最近交點的比例 `hitT`，臂長 = 線段長 × hitT − 留白。遇障立即縮短以避免穿牆，離障後用指數平滑恢復臂長。
- **設定**：`camera.profiles.*.arm.collisionEnabled`、`collisionMargin`、`recoverSpeed`、`objects[].cameraInteraction`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **限制**：2D 移動模式（SideAxis／TopDown2D）一律不避障，不管 `collisionEnabled`，臂長固定為區域設定值；牆或物件擋在中間時鏡頭不會拉近，可能直接擋住畫面。避障只檢測一條線段。球體掃掠 (Sphere Sweep，讓球體沿路徑移動來檢查碰撞) 則能涵蓋有厚度的區域。V2 的鏡頭近裁切面 (Near Clipping Plane，鏡頭前方最靠近的可繪製平面) 的四角仍可能碰到牆。敵人或子彈包住線段起點時會被略過，避免鏡頭縮到角色身上。
- **實作**：[CameraCollisionQuery.cpp](../../../Source/Camera/CameraCollisionQuery.cpp)（`RaycastCameraBlock`）、[CameraArm.cpp](../../../Source/Camera/CameraArm.cpp)

## 4.5 遮住玩家的物件半透明化

擋在鏡頭與玩家之間的物件會變半透明，離開後恢復。這只改物件的顯示，不移動鏡頭，和 4.4 是互相配合的兩件事。

- **使用技巧**。遮擋淡化 (Occlusion Fade) 以三條檢測線分別從鏡頭指向玩家 Body 膠囊的上端、中心和下端。任一條命中物件碰撞體就算遮擋。不透明度用指數平滑追向目標值，淡出與恢復各有速率。半透明外觀用 Alpha Dither (透明度抖色，按圖樣保留部分像素) 呈現，省去半透明排序。見 6.3。
- **設定**：淡化的外觀分三組 `occlusion.ground`（地面）、`occlusion.terrain`（足場／斜坡／圓柱／建築）、`occlusion.enemy`（敵人），各有 `opacity`、`fadeRatePerSecond`、`restoreRatePerSecond`（`gameplay_camera.json`）。哪些物件會淡化由 `objects[].cameraInteraction` 決定（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **限制**：三條線只是近似，蓋不住玩家整個輪廓。Photo Mode、編輯鏡頭或玩家死亡時不做遮擋判定。
- **實作**：[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)（`UpdateOcclusion`）、[CameraCollisionQuery.cpp](../../../Source/Camera/CameraCollisionQuery.cpp)（`IsCameraOccluding`）、[CameraInteractionState.h](../../../Source/Camera/CameraInteractionState.h)

鏡頭進入正在淡化的圓柱或 OBB 地形碰撞體時，地形會改為雙面繪製，從內側也看得到淡化中的表面。[StageTerrainBase.cpp](../../../Source/Object/Terrain/StageTerrainBase.cpp)

## 4.6 Look Ahead 與移動時自動轉向

LookAhead 輸入模式 (前視偏移) 把注視點往輸入方向移動，放開就回中。另外，玩家偏好開啟「視線移動基準」 (Camera-relative Movement，移動方向以鏡頭視角為基準) 時，角色移動且沒有手動轉視角，鏡頭會慢慢自動轉向 (Auto Reorientation)。

- **使用技巧**。輸入指定注視點相對於基準位置的目標偏移量，偏移以指數平滑追上。手動輸入優先於自動轉向。
- **設定**：`camera.profiles`、`lookAheadMaxOffset`、`lookAheadSmoothSpeed`、`lookAheadSpace`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **實作**：[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

## 4.7 鎖定時的構圖

鎖定構圖 (Lock-on Framing) 讓鏡頭繞著主角轉向敵人的方向。近距離看向兩人的中點，距離拉遠時以 SmoothStep (兩端變化較緩的插值曲線) 把注視點移向敵人，鏡頭臂也隨距離拉長。臂長只在執行時覆蓋，仍套用 4.4 的避障。解除鎖定時，視線以獨立的解鎖速率平滑回到主角。

- **大角度繞行加速** (依水平角差提高繞行速率)。主角越過敵人時，鏡頭臂的水平目標角度可能大幅改變。鏡頭沿最短角差 (Shortest-angle Interpolation，從較短的一側旋轉) 繞行。預設在 45° 以內維持基礎速率，超過後逐步加速，180° 時最高為基礎速率的兩倍。
- **同側偏移的視線補正** (主角和敵人偏向同側時加快水平回中)。當主角和敵人都在鏡頭前方，且一起偏向畫面同一側時，水平視線會額外加快，朝更靠近畫面中心的那一方追蹤。畫面中心回到兩人之間時，額外補正停止。
- **設定**：`lockOn.framing`、`armYawSpeed`、`armYawBoostStartDegrees`、`armYawBoostRatePerSecond`、`lockLookRecenterRatePerSecond`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **適用範圍**。Free3D + Orbit。補正只調整水平視線，雙方能否同時入鏡仍取決於相機位置與視野。
- **實作**。[GameplayCameraController.cpp](../../../Source/Camera/GameplayCameraController.cpp)

鎖定的選取、維持及解除見 [1.11](01_player_combat.md#111-鎖定的取得維持與解除)，換敵規則見 [1.12](01_player_combat.md#112-選敵與左右換敵)。

## 4.8 命中震動

中擊與重擊命中時觸發鏡頭震動 (Camera Shake)，強度與時間依攻擊強度設定。

- **使用技巧**：只偏移「繪製用鏡頭」的注視點（沿右、上方向畫出半徑逐漸縮小的圓），原始鏡頭不動，所以移動基準、跟隨與無人機瞄準都不受震動影響。
- **設定**：`hitShake`、`amplitudeDegrees`、`durationSeconds`、`cycles`（`gameplay_camera.json`）。[第 13 章](13_settings_data.md)
- **限制**：輕擊不震動。Photo Mode、編輯與勝利鏡頭會清除震動。
- **實作**：[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)（`GetRenderCamera`）

## 4.9 地面閃避的視野變化

地面前閃與後閃透過動作事件暫時改變視野角。前閃直接接跑步時會延續效果，結束跑步、反向煞車、離地或失去操作時恢復。後閃的效果會漸入，維持設定時間後漸出。

- **設定**：`actions.DashForward.events`、`actions.DashBackward.events`、`cameraShots.DashForwardFov`、`cameraShots.DashBackwardFov`、`fieldOfViewOffsetDegrees`、`blendInSeconds`、`blendOutSeconds`、`holdThroughRun`、`holdSeconds`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **實作**：[鏡頭演出事件](../../../Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp) · [跑步延續判定](../../../Source/Object/Character/Lucian/Action/LucianActionController.cpp)

## 4.10 鏡頭手法小辭典

| 手法 | 在 V2 的用途 | 節次 |
|---|---|---|
| 環繞鏡頭 (Orbit)／固定角度鏡頭 (FixedAngle) | 環繞鏡頭以角色為支點旋轉。固定角度鏡頭跟隨角色平移，維持區域指定的角度。 | 4.1 |
| 球面座標 (Spherical Coordinates) | 以水平角、俯仰角和臂長決定鏡頭在支點周圍的位置。 | 4.1 |
| 俯仰角限制 (Pitch Clamp)／視角復位 (Camera Reset) | 限制上下看可轉到哪裡。復位會將鏡頭帶回角色背後，固定角度區域則維持設定的角度。 | 4.2 |
| 鏡頭臂 (Camera Arm／Spring Arm) | 用支點、偏移、方向與臂長安排鏡頭位置。遇障時可縮短臂長。 | 4.3、4.4 |
| 位置延遲跟隨 (Camera Lag)／指數平滑 (Exponential Smoothing) | 鏡頭每幀消掉一部分位置差，比例依經過時間計算。視線、臂長及遮擋淡化也使用相同的平滑方式。 | 4.3–4.7 |
| 空間死區 (Camera Dead Zone)／平滑回中 (Smooth Recentering) | `focusRadius` 限制支點與角色之間所允許的偏差，`focusCentering` 控制這段距離縮小的速率。回中率為 0 時，半徑內可保持原支點。 | 4.3 |
| 射線檢測 (Raycast)／包圍盒 (Bounding Box) | 找出鏡頭路徑上最先碰到的碰撞體。AABB 的盒面沿世界軸排列，OBB 則可配合物件旋轉。 | 4.4、4.5 |
| 遮擋淡化 (Occlusion Fade)／透明度抖色 (Alpha Dither) | 用三條線判斷誰擋住主角，再依圖樣隱藏部分像素，讓主角從遮擋物後方看得到。 | 4.5 |
| 前視偏移 (Look Ahead)／移動時自動轉向 (Auto Reorientation) | 前者把注視點朝視角輸入方向偏移。後者在角色移動、玩家沒有手動轉視角時，讓鏡頭逐步轉向。 | 4.6 |
| SmoothStep／最短角差 (Shortest-angle Interpolation) | SmoothStep 讓過渡起點與終點的變化較緩。最短角差讓鏡頭跨過角度接縫時，沿較短的一側旋轉。 | 4.2、4.7 |
| 鎖定構圖 (Lock-on Framing)／大角度繞行加速 | 依雙方距離安排注視點和臂長。主角越過敵人等情況造成大角差時，鏡頭臂加快繞行。 | 4.7 |
| 同側偏移的視線補正 | 雙方都在鏡頭前方且偏向同一側時，額外加快水平視線，從偏移側把畫面中心拉回兩人之間。 | 4.7 |
| 鏡頭震動 (Camera Shake) | 命中時短暫偏移繪製用鏡頭的注視點，並逐步降低振幅。 | 4.8 |
| 視野角 (FOV)／視野角演出 (FOV Kick) | 視野角決定鏡頭可見的角度範圍，V2 以垂直視野角設定。閃避演出由動作事件暫時拉寬視野，再按設定漸入、維持和收回。 | 4.1、4.9 |

### 日本語版

エンジンの資料で使われている用語は、英語の設定名も併記する。V2 固有のカメラ処理には、動作が伝わる見出しを付けている。

| 用語 | V2 での動作 | 節 |
|---|---|---|
| オービットカメラ（Orbit）／固定角度カメラ（FixedAngle） | オービットカメラはキャラクターを支点に回り込む。固定角度カメラは、エリアで指定した向きを保ちながらキャラクターに追従する。 | 4.1 |
| 球面座標 | ヨー角、ピッチ角、アーム長で、支点から見たカメラの位置を決める。 | 4.1 |
| ピッチ角の制限／カメラリセット | 上下に向けられる角度を制限する。リセットするとカメラはキャラクターの背後に戻る。固定角度のエリアでは、エリアの設定角度を使う。 | 4.2 |
| スプリングアーム（V2 の `CameraArm`） | 支点、オフセット、向き、アーム長から、カメラを置く位置を決める。障害物が間に入るとアームを縮める。 | 4.3、4.4 |
| カメラの位置追従の遅延（Camera Lag）／指数平滑化 | カメラの位置を毎フレーム、目標位置へ少しずつ近づける。近づける割合はフレームの経過時間から求める。視線、アーム長、遮蔽物のフェードにも同じ平滑化を使う。 | 4.3–4.7 |
| デッドゾーン（Dead Zone）／センタリング（Recentering） | V2 では `focusRadius` をワールド空間の半径として扱い、キャラクターと支点の間に許容するずれを決める。`focusCentering` で支点をキャラクターへ戻す速さを調整する。値が 0 のとき、半径内では支点をその場に保てる。 | 4.3 |
| レイキャスト（Raycast）／バウンディングボックス（Bounding Box） | 支点からアーム先端までの線分で、最初に当たるコライダーを探す。AABB はワールド座標軸に沿った箱で、OBB は物体の回転に合わせられる箱。 | 4.4、4.5 |
| 遮蔽物のフェード／ディザリング（Alpha Dither） | 3 本のレイでキャラクターを遮る物体を判定する。その物体の画素をパターンに従って間引き、奥のキャラクターが見えるようにする。 | 4.5 |
| 注視点オフセット（V2 の `LookAhead`）／移動時のカメラ自動旋回 | `LookAhead` は視点入力の方向へ注視点をずらす。自動旋回は、キャラクターの移動中に手動の視点入力がないとき、カメラを徐々に回す。 | 4.6 |
| スムースステップ（SmoothStep）／最短方向の角度補間 | スムースステップは補間の始めと終わりで変化を緩やかにする。角度補間では、角度の境界をまたぐときも回転量が小さい方向を選ぶ。 | 4.2、4.7 |
| ロックオン時のフレーミング／角度差に応じた旋回加速 | キャラクターと敵の距離に応じて注視点とアーム長を調整する。敵を追い越したときなど、目標との水平角の差が大きいほどアームの旋回を速める。 | 4.7 |
| 両者が画面の片側に寄ったときの視線補正 | キャラクターと敵がカメラの前方にいて、両者が画面の同じ側に寄ったときに、視線を水平方向に補正し、画面の中心を両者の間へ早めに戻す。画面の中心が両者の間に入ると補正が止まる。 | 4.7 |
| カメラシェイク（Camera Shake） | 攻撃が当たると、描画用カメラの注視点を短時間ずらす。揺れの振幅は時間とともに小さくなる。 | 4.8 |
| 視野角（FOV）／回避時の視野角演出 | V2 は透視カメラの視野の広さを垂直視野角で設定する。回避時はアクションイベントで視野角を一時的に広げ、設定した時間に従って元に戻す。 | 4.1、4.9 |

#### 用語の参照先

- オービットカメラ、固定角度カメラ、スプリングアーム、追従の遅延、カメラシェイク。 [Epic Games のカメラモード](https://dev.epicgames.com/documentation/ja-jp/fortnite/43-10-fortnite-ecosystem-updates-and-release-notes) · [Spring Arm コンポーネント](https://dev.epicgames.com/documentation/ja-jp/unreal-engine/using-spring-arm-components?application_version=4.27) · [カメラの揺れ](https://dev.epicgames.com/documentation/ja-jp/unreal-engine/camera-shakes-in-unreal-engine)
- Dead Zone、再センタリング、フレーミングの用例。V2 の半径による判定と支点の戻し方は、この表の「V2 での動作」を参照。 [Unity Cinemachine の Framing Transposer](https://docs.unity3d.com/ja/Packages/com.unity.cinemachine%402.6/manual/CinemachineBodyFramingTransposer.html) · [Free Look Camera](https://docs.unity3d.com/ja/Packages/com.unity.cinemachine%402.6/manual/CinemachineFreeLook.html)
- ディザリング、スムースステップ、レイによる当たり判定、AABB の用例。 [Epic Games のマテリアルプロパティ](https://dev.epicgames.com/documentation/ja-jp/unreal-engine/unreal-engine-material-properties) · [Microsoft Learn の smoothstep](https://learn.microsoft.com/ja-jp/windows/win32/direct3dhlsl/dx-graphics-hlsl-smoothstep) · [Unity の Physics.Raycast](https://docs.unity3d.com/jp/460/ScriptReference/Physics.Raycast.html) · [Unity の Bounds](https://docs.unity3d.com/ja/460/ScriptReference/Bounds.html)
- ロックオン時に、キャラクターとターゲットの位置関係からカメラの注視点を決める国内開発の例。 [カプコンの特許公開公報 JP2014057811A](https://patents.google.com/patent/JP2014057811A/ja)
