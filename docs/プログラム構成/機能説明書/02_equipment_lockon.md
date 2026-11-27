# 第 2 章　劍、無人機與鎖定

角色的動畫、IK 與晃動都算完之後，才把骨骼姿勢與瞄準點交給裝備，所以外觀、判定與槍口用的是同一幀資料。數值在 [lucian.json](../../../assets/settings/lucian.json) 的 `sword`、`drone`、`lockOn`。

## 2.1 劍的掛接與收刀

Combat 模式時劍跟著右手，Normal 模式時回到背上。從手上收回背部時會平滑移動，不會瞬間跳位。

- **使用技巧**：骨骼掛接（Bone Attachment）——用骨骼名稱 `Hand.R`、`Chest` 找節點，取該骨骼的模型空間矩陣，乘上握持偏移與角色世界矩陣；收刀時把矩陣分解成位置、旋轉、縮放，位置用 Lerp、旋轉用四元數 Slerp，並以指數補間追近。
- **設定**：`sword.gripPosition`、`gripRotationDegrees`、`backPosition`、`backRotationDegrees`、`backFollowSpeed`。
- **限制**：劍是靜態模型，只是跟著骨骼動；掛在手上不等於有傷害，判定由動作事件開關。
- **實作**：[LucianSword.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSword.cpp)

## 2.2 無人機跟隨與瞄準

3D 場景中無人機停在角色旁的固定偏移位置並平滑跟隨。有鎖定目標時瞄準目標；沒有鎖定時，3D 沿鏡頭視線瞄準，2D（SideAxis／TopDown2D）平常和 3D 一樣以主角朝向為準跟在身後；只有推右類比（超過死區）或連續射擊時，才以 fireFollowSpeed 飛上環繞軌道，搖桿沒推時軌道點在主角正面，鎖定時只有射擊才上軌道。

- **使用技巧**：指數補間的位置與旋轉跟隨；未鎖定時從鏡頭位置沿視線打一條射線，同時查地形與敵人的 Hurt 圓柱，取較近的交點當瞄準點，再從實際槍口朝該點射擊（解決鏡頭與槍口位置不同的偏差）；2D 未鎖定時不打射線，瞄準點取「無人機位置 + 輸入方向 × aimRayDistance」，機首與子彈都與輸入方向平行；2D 繞行用「角度」等速旋轉而不是位置直線內插，軌道半徑才不會縮小。
- **設定**：`drone.offset`、`followSpeed`、`rotationSpeed`、`orbitDistance2D`、`orbitHeight2D`、`orbitAngularSpeed2D`（2D 以等角速度繞到瞄準方向，度／秒；2D 機首直接對準瞄準點，不補間）、`followLead`（3D の移動中の遅れを速度で先回りして打ち消す割合、0〜1）、`fireOffset`／`fireFollowSpeed`（連続射撃中は身側へ素早く寄る）、`sideSwitchCooldownSeconds`、`hoverAmplitude`／`hoverFrequency`（待機中の上下の漂い。連続射撃中と手の中では止まる）、`aimCameraFollowSpeed`（上を向いたときカメラ支点を子機へ寄せる速さ）、`shooting.aimRayDistance`、`shooting.aimPitchThresholdDegrees`、`shooting.aimTransitionSeconds`。3D 非ロック時は平常主役の正面（水平）へ撃ち、カメラ仰角が `aimPitchThresholdDegrees` 以上のときだけ画面中央を狙う。切替は `aimTransitionSeconds` で2点を補間する。
- **限制**：無人機本體不做環境避障；瞄準不預測敵人移動。
- **實作**：[LucianDrone.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianDrone.cpp)、[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)

## 2.3 連射與子彈

按鍵切換連射開關，每 0.1 秒一發。子彈是直線彈，命中地形或敵人、或壽命到期就移除。無人機貼牆時，如果槍口已經在牆的另一側，這一發不會生成。

- **使用技巧**：連射倒數保留餘數但一幀最多一發（長暫停後不會補射一大串）；子彈以移動路徑 Sweep 判定（見 8.4）；發射前用「無人機中心 → 槍口」的短線段對地形做射線查詢，防止隔牆出生；球模型與 Shader 在初始化時先建好，射擊時不重建 GPU 資源。
- **設定**：`drone.shooting` 的 intervalSeconds、projectileSpeed、projectileLifetimeSeconds、projectileRadius、muzzleOffset 與攻擊資料。
- **限制**：子彈不追蹤目標。Program 射擊只有入口，尚未實作。
- **實作**：[LucianDrone.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianDrone.cpp)、[DroneProjectile.cpp](../../../Source/Object/Projectile/DroneProjectile.cpp)

## 2.4 空中抓無人機緩降

空中長按跳躍，無人機飛到左手位置，抓到後下降速度被限制、可水平滑行；放開、接地或被中重擊打中就結束。抓握時身體會以左手為支點擺動。

- **使用技巧**：無人機追「左手骨骼」的每幀位置；身體擺動用彈簧式的慣性晃動（依水平速度變化產生偏移，限幅並衰減）。
- **設定**：`actions.PodHold`、`drone.grabSpeed`、`grabDistance`、`handOffset`、`podHoldSway`。
- **實作**：[LucianAction_PodHold.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_PodHold.cpp)

## 2.5 鎖定的取得、維持與解除

按鎖定鍵選一個敵人，再按一次或按鏡頭復位解除。目標超出保持距離就解鎖；目標死亡或被移除則自動補選下一個。瞄準點取敵人的 Hurt 碰撞體中心，不是腳底。

- **使用技巧**：只保存目標的物件 ID，每幀向 `ObjectManager` 重新查詢（不持有指標，敵人被刪也安全）；取得距離 30 與保持距離 35 不同，形成遲滯區間，避免在邊界反覆鎖定／解鎖。
- **設定**：`lockOn.acquireDistance`、`releaseDistance`。
- **限制**：候選不做遮蔽物檢查。畫面內的敵人優先；畫面內沒有候選時，才從鏡頭前方挑選。Rail 模式不能鎖定。
- **實作**：[LucianLockOn.cpp](../../../Source/Object/Character/Lucian/LucianLockOn.cpp)

## 2.6 選敵與左右換敵

初次鎖定優先選畫面內、最靠近畫面中央的敵人（橫向依畫面比例修正），距離相同時選離鏡頭較近的；畫面內沒有敵人時，改選鏡頭前方方向最接近的。鎖定中用 J／L 或右搖桿依畫面方向換敵：從目前目標在畫面上的位置，往輸入方向找最近的敵人；該方向沒有敵人就不換，不會循環。

- **使用技巧**：初次鎖定用投影後的畫面座標比較離中央的距離，畫面外的候選才用「鏡頭前向 · 朝敵人方向」的內積；換敵以「畫面距離 ×（1 + 角度偏差 × 2）」為分數，方向在 45° 內的優先，找不到時放寬到 100°；右搖桿換敵做邊緣偵測（跨過門檻才觸發一次，推住不連切）；搖桿放開時的回彈由輸入層的防回彈濾波擋掉（見 10.7 輸入），不會誤觸反向換敵。
- **設定**：`lockOn.switchStickDeadZone`（0.5）。
- **限制**：左右換敵只接在 Free3D 模式。
- **實作**：[LucianLockOn.cpp](../../../Source/Object/Character/Lucian/LucianLockOn.cpp)、[InputActions.cpp](../../../Source/Input/InputActions.cpp)
