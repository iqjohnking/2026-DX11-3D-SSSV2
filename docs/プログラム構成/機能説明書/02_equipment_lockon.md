# 第 2 章　劍與無人機

角色的動畫、IK 與晃動都算完之後，才把骨骼姿勢與瞄準點交給裝備，所以外觀、判定與槍口用的是同一幀資料。數值在 [lucian.json](../../../assets/settings/lucian.json) 的 `sword`、`drone`。

## 2.1 劍的掛接與收刀

Combat 模式時劍跟著右手，Normal 模式時回到背上。從手上收回背部時會平滑移動，不會瞬間跳位。

- **使用技巧**：骨骼掛接（Bone Attachment）——用骨骼名稱 `Hand.R`、`Chest` 找節點，取該骨骼的模型空間矩陣，乘上握持偏移與角色世界矩陣；收刀時把矩陣分解成位置、旋轉、縮放，位置用 Lerp、旋轉用四元數 Slerp，並以指數補間追近。
- **設定**：`sword.gripPosition`、`gripRotationDegrees`、`backPosition`、`backRotationDegrees`、`backFollowSpeed`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：劍是靜態模型，只是跟著骨骼動；掛在手上不等於有傷害，判定由動作事件開關。
- **實作**：[LucianSword.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSword.cpp)

## 2.2 無人機跟隨與瞄準

3D 場景中，無人機會跟隨主角身旁的目標位置。已[鎖定敵人](01_player_combat.md#111-鎖定的取得維持與解除)時瞄準該目標。未鎖定時通常水平瞄準主角正面，鏡頭仰角達到門檻後改瞄準畫面中央，切換時在兩個瞄準點之間補間。2D 場景中通常跟在主角後方，操作右搖桿瞄準或連射時才移到環繞位置。

- **使用技巧**：3D 瞄準畫面中央時，從鏡頭向地形與敵人的 Hurt 碰撞體做射線查詢，實際槍口朝較近的交點瞄準。2D 未鎖定時採用輸入方向，環繞位置按角度更新。一般跟隨、2D 環繞和在頭頂生成時，都會把位置限制在牆前。
- **設定**：`drone.offset`、`followSpeed`、`rotationSpeed`、`orbitDistance2D`、`orbitHeight2D`、`orbitAngularSpeed2D`、`followLead`、`fireOffset`、`fireFollowSpeed`、`catchUpDistance`、`sideSwitchCooldownSeconds`、`hoverAmplitude`、`hoverFrequency`、`aimCameraFollowSpeed`、`shooting.aimRayDistance`、`shooting.aimPitchThresholdDegrees`、`shooting.aimTransitionSeconds`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **超距追趕**：一般跟隨時，若無人機與主角相距超過 `catchUpDistance`，就快速追到已做避障修正的目標點。追趕期間略過逐步移動的路徑碰撞檢查，抵達後恢復一般跟隨。瞄準不預測敵人的移動。
- **實作**：[LucianDrone.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianDrone.cpp)、[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)

## 2.3 連射與子彈

按鍵切換連射，發射間隔依 `drone.shooting.intervalSeconds` 設定。子彈直線飛行，命中地形或敵人、或壽命到期時移除。無人機與槍口之間有牆時不發射。成功發射時，若配置了槍口特效，就在槍口沿射擊方向播放。射擊時是否瞄準敵人，沿用[鎖定狀態](01_player_combat.md#111-鎖定的取得維持與解除)。

- **使用技巧**：連射倒數保留餘數但一幀最多一發（長暫停後不會補射一大串）；子彈以移動路徑 Sweep 判定（見 8.4）；發射前用「無人機中心 → 槍口」的短線段對地形做射線查詢，防止隔牆出生；球模型與 Shader 在初始化時先建好，射擊時不重建 GPU 資源。
- **設定**：`drone.shooting.intervalSeconds`、`projectileSpeed`、`projectileLifetimeSeconds`、`projectileRadius`、`muzzleOffset`、`muzzleEffect`、`attack`（`lucian.json`）；`DroneMuzzle`（`particles.json`）。[第 13 章](13_settings_data.md)
- **限制**：子彈不追蹤目標。Program 射擊只有入口，尚未實作。
- **實作**：[LucianDrone.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianDrone.cpp)、[DroneProjectile.cpp](../../../Source/Object/Projectile/DroneProjectile.cpp)

## 2.4 空中抓無人機緩降

空中長按跳躍，無人機飛到左手位置，抓到後下降速度被限制、可水平滑行；放開、接地或被中重擊打中就結束。抓握時身體會以左手為支點擺動。

- **使用技巧**：無人機追「左手骨骼」的每幀位置；身體擺動用彈簧式的慣性晃動（依水平速度變化產生偏移，限幅並衰減）。
- **設定**：`actions.PodHold`、`drone.grabSpeed`、`grabDistance`、`handOffset`、`podHoldSway`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **實作**：[LucianAction_PodHold.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_PodHold.cpp)
