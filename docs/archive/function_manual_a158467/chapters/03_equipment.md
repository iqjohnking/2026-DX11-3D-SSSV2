# 第 3 章　劍與無人機

本章對應F045至F056，共12個原盤點索引，快照為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。只核對程式實作，未執行遊戲。

## 系統概觀

LucianCharacter直接持有LucianSword與LucianDrone。角色完成動作、移動、動畫、IK及晃動後，把世界位置、骨骼姿勢、模式與瞄準點交給裝備。裝備只處理自身姿勢與射擊；劍的攻擊開關由動作事件控制，命中傷害則由角色與碰撞系統完成。

主要順序為角色姿勢完成 → 計算鎖定或自由瞄準 → 更新子機與劍 → 同步劍判定 → 更新子機射擊。這個順序使視覺、碰撞與槍口使用同一幀資料。

**跨章關聯** 第2章處理命中規則，第4章供應鎖定點，第7章供應骨骼姿勢，第9章負責刀光，第10章處理彈道碰撞。

**盤點修正** F051須區分3D攝影機視線與2D角色／輸入方向。F056包含已接入的抓握身體慣性晃動，沿用原索引不新增編號。README早期段落的子機射擊與PodHold未實作敘述已過時。一般／戰鬥持劍模式也不能視為敵人AI的交戰狀態判定。

## 功能說明

### F045 劍掛接到右手骨骼

**實作狀態** 遊戲已接入。

**用途與觸發** 角色進入 Combat 模式時，劍跟隨右手，讓揮刀外觀與動畫姿勢一致。LucianSword.Initialize 查找 Hand.R 及 Chest，缺少必要節點便初始化失敗，不依賴匯入後固定骨骼序號。

**流程與設定** LucianCharacter 在動畫取樣、IK及晃動完成後，把當前 Hand.R 模型空間行列交給 Sword.Update。劍先套用 sword.gripPosition、gripRotationDegrees 與素材縮放，再乘角色世界行列，得到繪製與攻擊判定共用的姿勢。

**關聯與限制** 偏移在 assets/settings/lucian.json。劍使用靜態模型，透過骨骼掛接移動；揮刀傷害仍須由事件開啟判定，僅掛到手上不產生命中。分身劍演出可暫時隱藏原劍。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianSword.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L91)。

### F046 劍背負掛接與平滑收回

**實作狀態** 遊戲已接入。

**用途與觸發** Normal 模式使用 Chest 掛接點，讓劍回到背部。從 Combat 返回時，會保留最後握持姿勢作為收回起點，避免手上與背部位置直接跳換。

**流程與設定** Sword.Update 以 sword.backPosition、backRotationDegrees 建立目標背負姿勢，將目前與目標行列分解為位置、旋轉、縮放。位置及縮放使用 Lerp，旋轉使用 Slerp，再以 BackFollowSpeed 的指數比例追近。首次初始化直接建立有效背負姿勢。

**關聯與限制** 數值位於 lucian.json.sword，角色世界變換最後才套入。此收回是裝備姿勢平滑，不等同 AttackA／B 的收招動畫；收招仍可維持 Combat，待機逾時後才由模式切換決定背負。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianSword.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L108)。

### F047 一般與戰鬥持劍模式

**實作狀態** 遊戲已接入。

**用途與觸發** LucianCharacter 保存 Mode.Normal／Combat，獨立於走路、跳躍或攻擊動作狀態。進入劍攻擊會切成 Combat，裝備依 IsCombatModeActive 選右手或背部；角色移動或跳躍會保留模式。

**流程與設定** SetMode 重設戰鬥待機計時。角色接地且沒有移動時，Combat 顯示 CombatIdle；持續達 actions.CombatIdle.timeoutSeconds 後回 Normal，設定快照為3秒。移動、空中或其他動作使這段待機計時重新開始。

**關聯與限制** 這個模式控制待機顯示與持劍位置，尚無依所有敵人追蹤狀態統計交戰狀態的接線。不能用拔刀模式推定敵人已發現玩家，也不涉及武器種類切換。

**主要實作** [Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L590)、[Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L338)。

### F048 無人機位置平滑跟隨

**實作狀態** 遊戲已接入。

**用途與觸發** 一般3D狀態中，無人機保持角色旁的指定位置，隨移動與轉向平滑跟隨。LucianCharacter.UpdateWeapons 傳入角色位置與動作控制器的 FollowYaw，避免旋轉攻擊使無人機被迫繞圈。

**流程與設定** Drone.Update 先把 drone.offset 依角色跟隨角旋轉，加入角色位置；UpdatePose 再以 FollowSpeed 的指數比例 Lerp 現有位置。第一次收到姿勢時直接到位，同時依模型尺寸與 DisplayDiameter 正規化大小。

**關聯與限制** 參數位於 lucian.json.drone。PodHold 走手部靠近分支，SideAxis／TopDown2D 走平面軌道分支。一般跟隨未對無人機本體做完整環境避障，射擊前只另外檢查發射口。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L120)。

### F049 無人機方向平滑與上下瞄準

**實作狀態** 遊戲已接入。

**用途與觸發** 無人機跟隨、2D定位或抓握更新都會進入 UpdatePose，依跟隨方向或指定瞄準點調整朝向，避免轉身時立即跳角。

**流程與設定** 沒有瞄準點時採角色朝向加模型正面補正；有瞄準點時用水平距離及高度差求 yaw 和俯仰效果。素材正面是局部+X，上下指向以局部Z旋轉表達，yaw差使用 remainder 取最短角，再以 RotationSpeed 指數補間。

**關聯與限制** drone.rotationSpeed 在 lucian.json。這個旋轉會影響發射口座標，但 Fire 有瞄準點時直接用發射口至該點決定彈道，因此畫面轉頭尚未追完並不會強制讓子彈沿舊朝向射出。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L185)。

### F050 無人機瞄準鎖定敵人

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家已有有效鎖定目標時，UpdateWeapons 先取得 GetLockOnTargetPosition，作為無人機共同瞄準點。3D相機是否因鎖定轉動，與這個子機瞄準是不同入口。

**流程與設定** Drone.UpdatePose 朝瞄準點調整外觀；Fire 從換算後的 muzzle 指向同一點生成方向。2D狀態還會把敵人方向投影到移動平面，決定無人機應繞到角色哪一側，射擊仍指向目標實際空間位置。

**關聯與限制** 目標取得與距離設定來自 lucian.json.lockOn；位置通常使用敵人的 Hurt 中心。此處直接取當前位置，沒有預測移動敵人的提前量。鎖定本身不做遮牆篩選，彈道碰撞才會阻止穿過地形。

**主要實作** [Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L1045)。

### F051 未鎖定時的3D視線與2D方向瞄準

**實作狀態** 遊戲已接入，需修正原盤點的3D瞄準描述。

**用途與觸發** 沒有鎖定目標時，3D依攝影機視線瞄準；SideAxis或TopDown2D則使用角色前方或 PodAim 的平面方向。這是原盤點需要更正的地方，3D一般情況不能概括為依角色前方。

**流程與設定** 3D從 Camera 位置沿 Target方向建立射線；2D從子機軌道中心沿輸入方向建立射線。長度使用 drone.shooting.aimRayDistance，同時查詢地形及敵人Hurt圓柱，取較近的交點作瞄準點，最後從實際槍口射向該點。

**關聯與限制** 這可處理鏡頭與槍口偏移，但未使用敵人移動預測；未鎖定射線的敵人查詢目前只處理有效 Hurt Cylinder。沒有有效相機時才可能退回子機自身朝向。

**主要實作** [Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L1045)。

### F052 2D平面子機繞行與瞄準

**實作狀態** 遊戲已接入。

**用途與觸發** SideAxis及TopDown2D下，無人機依可操作的2D方向繞角色定位，玩家可透過 PodAim 指向不同射擊方向；已鎖定時優先使用敵人方向。

**流程與設定** 角色端建立 planeRight、planeUp與planeNormal，把方向投影至平面。Drone.Update2D 依有號角度補間軌道方向，再乘 orbitDistance2D，加入角色位置及 orbitHeight2D。它使用角度補間，避免位置直線內插時軌道半徑縮小。

**關聯與限制** 參數位於 lucian.json.drone。SideAxis 使用指定移動軸及世界上方向，TopDown使用水平平面與鏡頭水平右方向。Rail未使用此2D分支；PodHold期間則以抓手流程優先。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L157)。

### F053 持續射擊開關與間隔

**實作狀態** 遊戲已接入。

**用途與觸發** 角色可操作時，PodFireToggle 按下會呼叫 TryToggleContinuousFire，切換無人機自持的連射狀態。角色動作與射擊開關分開，可在允許操作的移動、攻擊或空中狀態持續射擊。

**流程與設定** 每幀完成裝備位置與瞄準後，UpdateShooting 以遊戲時間扣倒數，開啟且倒數到零才 Fire。下一次倒數加上 intervalSeconds，保留正常時間餘數；單次更新最多發射一發，長暫停後不補射大量子彈。

**關聯與限制** drone.shooting.intervalSeconds 在 lucian.json，快照為0.1秒。死亡與勝利會停止射擊，動畫預覽或操作停用時不推進此入口。Program另有空入口，並未因一般連射完成而實作。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L249)。

### F054 無人機子彈建立與生命週期

**實作狀態** 遊戲已接入。

**用途與觸發** Fire 在資源與姿勢有效時，建立 DroneProjectile，使用當前發射口位置、瞄準方向、速度、壽命及Attack設定，再交由ObjectManager加入世界。共享球模型與Shader在無人機初始化時先準備，射擊當下不重建GPU資源。

**流程與設定** projectileSpeed、projectileLifetimeSeconds、projectileRadius、Diffuse與Emission及攻擊資料位於 lucian.json.drone.shooting。子彈每幀提交移動路徑Sweep，與地形及敵人Hurt比較，命中時扣血、播放DroneHit並要求移除，壽命到期也移除。

**關聯與限制** DroneProjectile與敵方BulletManager使用不同管理及繪製路徑。它是直線彈，生成後沒有追蹤鎖定敵人或持續修正方向。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L220)、[Source/Object/Projectile/DroneProjectile.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Projectile/DroneProjectile.cpp#L45)。

### F055 發射口防隔牆生成

**實作狀態** 遊戲已接入。

**用途與觸發** 無人機貼牆時，模型的槍口偏移可能越過牆面；Fire 在建立彈體前，先檢查子機中心至槍口的線段，避免子彈直接出生於另一側。

**流程與設定** muzzleOffset 先依無人機當前旋轉轉成世界偏移，產生muzzle，再使用CollisionSystem.RaycastStage。若命中任一地形，當次Fire直接返回，不新增子彈及發射音效。發射口偏移位於 lucian.json.drone.shooting。

**關聯與限制** 這個保護只處理生成前的短線段；飛行中的地形阻擋及最近命中由DroneProjectile的Sweep處理。無人機位置本身未因此被推出牆外；本次發射被拒絕時，連射計時仍照原間隔排下一次嘗試。

**主要實作** [Source/Object/Character/Lucian/Equipment/LucianDrone.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianDrone.cpp#L220)。

### F056 空中抓子機、緩降與放手

**實作狀態** 遊戲已接入。

**用途與觸發** freeTransitions 在空中持續按跳躍達holdSeconds後，開始PodHold並播放AirFloat。Drone.UpdateGrab朝每幀左手位置移動，進入grabDistance後固定貼手；到手前仍維持原空中下落。

**流程與設定** 到手後ApplyPodHoldMovement限制下降速度至phase.fallSpeed，水平速度改用actions.PodHold.maxSpeed並逐漸轉向。鬆開跳躍、接地或中重擊中斷會結束。設定分散於lucian.json的PodHold、drone.grabSpeed／grabDistance／handOffset及podHoldSway。

**關聯與限制** 到手時還依水平速度變化產生以左手為支點的身體晃動，限幅並衰減。這是實際已接入的抓握緩降，README部分舊段仍寫待實作；沒有看到Pod推進跳躍。

**主要實作** [Source/Object/Character/Lucian/Action/LucianAction_PodHold.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_PodHold.cpp#L12)、[Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L423)。

