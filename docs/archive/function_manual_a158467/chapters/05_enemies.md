# 第五章 敵人與敵方攻擊

本章對應 F066 至 F086，固定檢查版本為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。結論均為靜態程式碼核對，沒有執行遊戲驗證操作與視覺品質。

## 系統概觀與主要流程

近戰及遠距離機器人共用 EnemyRobotBase 的模型、動畫、體力、受擊與死亡處理。AI 控制器選擇下一個行為，ActionController 判斷能否開始並執行，移動元件處理地形，動畫事件觸發射擊與死亡收尾。近戰另外持有放電球、電弧與地面警告，遠距離把生成的子彈交給 BulletManager。

正常每幀依序推進動畫與通知、選擇 AI 行為、執行動作及地形移動、同步 Body/Hurt。受控升空時暫停一般 AI，改走升空移動。共用受傷規則見第二章，碰撞與推擠見第十章，粒子及音效見第九章與第十三章。

## 本章盤點界線

敵人取得場景建立時指定的玩家。近戰的繞障僅使用前方與左右候選方向探測。Run、WalkBack 等底層動作能力的存在，不能直接推導近戰 AI 會自主選用它們。以下保留原始功能編號，將更精確的限制寫在各項內。

### F066 近戰機器人敵人

**實作狀態**　遊戲已接入。

**用途與行為**　提供會接近玩家並以蓄電放電攻擊的具體敵人類型。其模型、電極特效與攻擊規則均已接上共用的敵人生命週期。

**觸發與處理流程**　建立 EnemyRobotMelee 後，由 EnemyRobotBase::Initialize 載入體力、移動、動畫及模型，再建立額外球形攻擊判定。每幀先選 AI 行為，再由動作控制器執行移動與放電。

**設定與關聯**　數值來自 assets/settings/enemy_robot.json，動畫來自 enemy_robot_animations.json；地面預警物件由場景建立端掛接。

**界線與限制**　名稱中的近戰目前對應周圍放電，沒有近戰連段或武器揮擊。它與遠距離機器人共用基底，但使用自己的 AI 及攻擊控制器。

**主要實作**　[EnemyRobotMelee.cpp 第 29 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L29)。

### F067 遠距離機器人敵人

**實作狀態**　遊戲已接入。

**用途與行為**　提供會保持射擊距離並向玩家發射球形彈幕的敵人類型，包含接近、後退、瞄準及射擊週期。

**觸發與處理流程**　EnemyRobotRanged::InitializeVariant 讀取射擊設定，依 pattern 名稱取得彈幕規則，再向 BulletManager 確認外觀名稱。初始化成功後，AI 選動作，動畫 Shoot 事件才真正產生子彈。

**設定與關聯**　設定分散於 enemy_robot_ranged.json、bullet_patterns.json 及 bullet_styles.json；動畫素材與通知仍使用共通敵人動畫檔。

**界線與限制**　任一彈幕或外觀名稱無效會導致此敵人建立失敗。射出的子彈交由 BulletManager 獨立更新，敵人本體並不逐顆持有。

**主要實作**　[EnemyRobotRanged.cpp 第 20 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotRanged.cpp#L20)。

### F068 依偵測距離追蹤指定玩家

**實作狀態**　遊戲已接入。

**用途與行為**　以指定玩家的存活、陣營及偵測範圍，控制新的追蹤與後續攻擊要求，避免失效目標繼續建立一般行為。

**觸發與處理流程**　FindTargetPosition 先鎖定建立時收到的 weak_ptr。一般選擇流程將水平距離和 Walk.DetectionRange 比較，超範圍時要求 Idle；遠距離 AI 也清除轉向目標及剩餘波數。

**設定與關聯**　範圍由各敵人設定檔 actions.Walk 的 detectionRange 決定，生死與陣營由 CharacterBase 提供。

**界線與限制**　盤點修正。沒有多目標搜尋、一般視野錐或發現時的遮擋檢查。已開始的放電會先略過範圍判斷，Shoot 也可拒絕 Idle 要求，仍依自己的完成或中斷規則結束。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 234 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L234)；[EnemyRobotRangedAIController.cpp 第 21 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.cpp#L21)。

### F069 接近目標與停止距離

**實作狀態**　遊戲已接入。

**用途與行為**　讓敵人往目標移動並停在設定距離，減少貼住玩家或單幀移動穿過停止位置的現象。

**觸發與處理流程**　近戰 AI 用 CanApproach 比較目前距離與 StopDistance。共用 CalculateMoveVelocity 計算朝向目標的水平速度，將速度限制為當幀最多抵達停止距離，實際移動再交給地形解算。

**設定與關聯**　MaxSpeed、StopDistance、DetectionRange 來自對應動作設定；遠距離敵人另有 AttackRange 與 RetreatDistance 決定保持射擊區間。

**界線與限制**　使用明確移動方向繞障時不套用目標停止距離。敵人行動層支援 Run、WalkBack，但近戰 AI 一般以 Walk 主動接近。

**主要實作**　[EnemyRobotActionControllerBase.cpp 第 152 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.cpp#L152)。

### F070 敵人朝向目標的旋轉

**實作狀態**　遊戲已接入。

**用途與行為**　讓走路、待機或射擊中的敵人逐漸面向玩家，並使實際射擊方向使用模型當下的朝向。

**觸發與處理流程**　移動時 CalculateMoveVelocity 呼叫 RotateToward，待機及射擊時 UpdateState 呼叫 FaceMoveTarget。目標 Yaw 由水平向量計算，用 remainder 取得最短角差，再依每幀最大旋轉角限制變化。

**設定與關聯**　各動作的 TurnSpeed 控制角速度。遠距離射擊的 AimTolerance 另外判斷方向是否已足夠接近，之後才允許開始射擊。

**界線與限制**　垂直方向不參與本體朝向；速度為零時保持原方向。固定第一波方向的彈幕會在後續波移除轉向目標。

**主要實作**　[EnemyRobotActionControllerBase.cpp 第 188 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.cpp#L188)。

### F071 近戰敵人的牆壁阻擋偵測

**實作狀態**　遊戲已接入。

**用途與行為**　在選定移動方向前，預先檢查角色沿該方向能走多少，作為繞障與卡住處理的依據。

**觸發與處理流程**　CanMove 以 ProbeDistance 建立測試位移，再呼叫移動元件 ConstrainBodyPush。允許位移與要求位移的水平差超過 ProgressDistance，就認為牆壁阻擋，並把結果交給 UpdateWallApproach。

**設定與關聯**　ProbeDistance、ProgressDistance 與 WallApproachSeconds 由 enemy_robot.json 的 meleeAI 設定。實際牆壁形狀沿用共用地形碰撞資料。

**界線與限制**　這是局部前方探測，沒有產生全域路線。偵測到牆壁後仍可先繼續朝牆走指定秒數，之後才開始候選方向繞障。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 34 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L34)。

### F072 左右候選方向繞障

**實作狀態**　遊戲已接入。

**用途與行為**　讓近戰敵人在正面方向不可行時，嘗試斜向走出障礙邊緣，提供局部的路徑修正。

**觸發與處理流程**　UpdateMovement 把朝向玩家的水平向量，依 CandidateAngleDegrees 分別向兩側旋轉，依固定順序呼叫 CanMove。第一個可行方向成為 m_DetourDirection；兩邊都不可行就回到 Idle。

**設定與關聯**　候選角度及持續秒數寫在 meleeAI。碰撞、可落腳表面的判斷與直線接近共用，沒有額外導航資料。

**界線與限制**　盤點修正。這套能力是左右候選方向的局部繞障，沒有 NavMesh、A* 或繞過大型複雜地形的全域保證。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L191)。

### F073 繞障方向保持

**實作狀態**　遊戲已接入。

**用途與行為**　在成功找到側向通道後維持一段時間，減少每幀重新選左右造成搖擺。

**觸發與處理流程**　取得候選方向時保存 m_DetourDirection，並把 m_DirectionRemaining 設為 DirectionHoldSeconds。之後每幀先倒數，只要剩餘時間仍大於零且同方向 CanMove 成立，就繼續使用它。

**設定與關聯**　數值由 enemy_robot.json 的 meleeAI.directionHoldSeconds 決定；方向不可行或保持時間用完後，再重新判斷直線追蹤與其他候選。

**界線與限制**　保持的是世界水平向量，期間不持續追著玩家轉動該向量。受擊、放電、落下或重設 AI 時，部分偵測計時會重新建立。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L191)。

### F074 移動進度與卡住偵測

**實作狀態**　遊戲已接入。

**用途與行為**　判斷敵人看似持續移動，實際位置卻沒有足夠進展的情況，避免無限停在障礙旁執行相同行為。

**觸發與處理流程**　UpdateStuck 以目前位置和 m_ProgressPosition 的水平差比較 ProgressDistance。達到門檻便更新基準並歸零卡住時間，否則累積 m_StuckSeconds；另外獨立累積繞障經過時間。

**設定與關聯**　StuckSeconds、ProgressDistance、DetourTimeoutSeconds 由 meleeAI 控制。後續是否等待重試由 F075 處理。

**界線與限制**　放電、受擊、死亡或沒有接地時會停止把靜止當成移動失敗。判斷只看位移幅度，並沒有計算是否真正更靠近玩家。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 157 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L157)。

### F075 繞障逾時後等待重試

**實作狀態**　遊戲已接入。

**用途與行為**　當敵人長時間沒有進展或繞障耗時過久，暫時停止追蹤並稍後重試，控制持續撞牆的行為。

**觸發與處理流程**　UpdateStuck 達門檻後設置 m_IsWaiting 和 RetrySeconds，並要求 Idle。UpdateWaiting 每幀倒數，結束時清除繞障、方向與進度記錄，使下一次追蹤重新評估當前地形。

**設定與關聯**　RetrySeconds 決定等待時間，StuckSeconds 與 DetourTimeoutSeconds 是進入等待的兩種來源，均位於 meleeAI。

**界線與限制**　等待期間仍可觸發放電威嚇；進入正常放電的距離與視線判斷在等待處理之前執行，因此近處玩家可能使敵人提早進入攻擊。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 109 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L109)。

### F076 等待期間的週期性放電

**實作狀態**　遊戲已接入。

**用途與行為**　讓因追蹤失敗而等待的近戰敵人仍能週期性放電，提供一種持續威脅及視覺反應。

**觸發與處理流程**　Update 每幀減少 m_ThreatRemaining；UpdateWaiting 中，只要等待尚未結束、威嚇倒數歸零且動作控制器接受 ElectricAttack，就重設 ThreatIntervalSeconds。實際蓄力與放電沿用一般攻擊流程。

**設定與關聯**　間隔由 meleeAI.threatIntervalSeconds 控制，動作仍受接地、放電恢復時間及 TriggerRange 開關限制。

**界線與限制**　這個分支沒有再次驗證玩家是否在放電半徑內或牆壁是否阻擋，因而可在追不上玩家時原地空放；它不是額外的遠距離攻擊。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 109 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L109)。

### F077 落腳處與允許落差檢查

**實作狀態**　遊戲已接入。

**用途與行為**　避免近戰敵人為了直接追蹤玩家，無條件走入沒有可落腳表面的深處。

**觸發與處理流程**　CanMove 通過牆壁位移檢查後，在預測位置呼叫 EnvironmentSurfaceQuery::FindSurface，以目前高度減 MaxDropHeight 作下限，預測高度加 GroundProbeHeight 作上限，尋找有效上表面。

**設定與關聯**　MaxDropHeight 及 GroundProbeHeight 位於 meleeAI；支援的表面來自共用地形集合，和 Foot IK 查詢共用幾何能力。

**界線與限制**　只要預測點查到範圍內表面就可行，沒有完整落下軌跡或跳躍求解。遠距離 AI 沒有呼叫這組近戰專用的 CanMove。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 34 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L34)。

### F078 向下方玩家接近邊緣

**實作狀態**　遊戲已接入。

**用途與行為**　讓玩家位於較低的平台時，近戰敵人能繼續走到邊緣，避免被一般水平停止距離提早擋住。

**觸發與處理流程**　UpdateMovement 發現正向可行，且玩家高度低於目前位置減 GroundProbeHeight，就明確設定朝玩家的移動方向，接著要求 Walk 或目前保留的移動狀態。實際離邊、落下與落地仍由移動元件處理。

**設定與關聯**　高度門檻與允許下降深度分別由 GroundProbeHeight、MaxDropHeight 控制，兩者均在 meleeAI。

**界線與限制**　仍必須先通過 CanMove 的牆壁及下方表面檢查。這個分支不增加跨越深坑、跳向對岸或主動跳躍的行為。

**主要實作**　[EnemyRobotMeleeAIController.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp#L191)。

### F079 放電蓄力與地面預警

**實作狀態**　遊戲已接入。

**用途與行為**　在近戰範圍攻擊前提供準備時間，讓玩家能從地面圈與電極特效辨識即將發生的放電。

**觸發與處理流程**　EnterState(ElectricAttack) 停止水平移動、維持方向並開始 ChargeSeconds 倒數，同時開啟蓄電電弧與音效。Update 取得蓄力進度，交給 GroundAttackWarning，以固定半徑、逐漸變濃的圈表示。

**設定與關聯**　electricAttack 的 chargeSeconds、radius、warningColor 控制演出；電弧層資料在 particles.json。

**界線與限制**　蓄力中離地會取消，受擊等狀態切換也會清理預警與蓄力音。圈表示設定的攻擊半徑，實際傷害使用身體中心的球形判定。

**主要實作**　[EnemyRobotMeleeActionController.cpp 第 32 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.cpp#L32)；[EnemyRobotMelee.cpp 第 142 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L142)。

### F080 全周放電與有效時間

**實作狀態**　遊戲已接入。

**用途與行為**　以敵人身體中心周圍的球形範圍傷害玩家，同時控制攻擊留下多久及何時能再次攻擊。

**觸發與處理流程**　蓄力歸零後 OnElectricDischarge 寫入球的中心、Radius 及 Attack，啟用 Collider 並設定 ActiveSeconds。EnemyRobotMelee::Update 倒數後關閉判定，動作控制器另以 RecoverySeconds 管理收招。

**設定與關聯**　傷害、命中強度、半徑、有效時間及恢復時間位於 electricAttack，命中傷害經 CharacterBase::TakeHit。

**界線與限制**　攻擊發生時建立的球心沒有每幀跟隨敵人重算。開始攻擊前一般會查牆，放電命中本身沒有逐目標再做地形遮擋檢查。

**主要實作**　[EnemyRobotMelee.cpp 第 230 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L230)。

### F081 每輪放電的單次傷害命中

**實作狀態**　遊戲已接入。

**用途與行為**　避免同一輪有效時間內，玩家每幀或多個 Hurt Collider 反覆扣血。

**觸發與處理流程**　放電時把 m_HasElectricDischargeHit 設為 false。OnCollision 確認本體存活、判定為 Attack 對 Hurt、敵我與攻擊啟用狀態後，先設旗標再呼叫 TakeHit；之後的碰撞直接略過。

**設定與關聯**　這個布林值由 EnemyRobotMelee 持有，與 ActiveSeconds 搭配；精準迴避 Sensor 的採否會先經 ResolveCollisions 處理。

**界線與限制**　盤點修正。程式使用一個全域於該輪放電的旗標，表示該輪總共只接受一次傷害命中。它沒有依每位玩家或每個敵對目標保存個別命中表。

**主要實作**　[EnemyRobotMelee.cpp 第 287 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L287)。

### F082 射擊距離、後退與瞄準完成判斷

**實作狀態**　遊戲已接入。

**用途與行為**　讓遠距離敵人維持可射擊區間，太近時後退、太遠時靠近，方向及冷卻條件都成立才開火。

**觸發與處理流程**　SelectAction 依序比較 RetreatDistance、AttackRange，再檢查冷卻與 IsAimed。IsAimed 以目前 Yaw 和目標水平角差判斷 AimTolerance，未瞄準完成時先待機轉向。

**設定與關聯**　shooting 內的 attackRange、retreatDistance、cooldownSeconds、aimTolerance 與 actions 的移動速度共同決定行為。

**界線與限制**　這裡沒有射線視線判斷或近戰式局部繞障。它可能對著牆開始射擊，射出的子彈再由地形碰撞停止。

**主要實作**　[EnemyRobotRangedAIController.cpp 第 89 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.cpp#L89)。

### F083 單發、多發與水平扇形彈幕

**實作狀態**　遊戲已接入。

**用途與行為**　透過同一套資料定義，產生正面單發或多顆等角度排列的扇形彈幕。

**觸發與處理流程**　動畫 Shoot 事件呼叫 OnShootEvent。它取得敵人世界朝向與 MuzzleOffset，Count 大於一時把 SpreadDegrees 平分為 count−1 個間距，再旋轉每顆速度並交給 BulletManager::Spawn。

**設定與關聯**　bullet_patterns.json 指定 count、spreadDegrees、projectileSpeed、存活時間、半徑及外觀；攻擊傷害來自敵人的 shooting.attack。

**界線與限制**　子彈以水平直線飛行，這個方法不處理垂直瞄準、追蹤彈、弧線或任意編排陣形。單發時忽略扇形角度。

**主要實作**　[EnemyRobotRanged.cpp 第 52 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotRanged.cpp#L52)。

### F084 多波射擊與方向保持

**實作狀態**　遊戲已接入。

**用途與行為**　讓一次攻擊包含數波射擊，並可選擇每波追蹤玩家或維持第一波方向，形成不同閃避節奏。

**觸發與處理流程**　AI 開始 Shoot 時記錄 Waves；每次實際發射後 OnWaveFired 減一。EachWave 保留目標位置，LockAtStart 在第一波發射後把方向鎖住，後續移除轉向目標。全部完成才開始整組冷卻。

**設定與關聯**　bullet_patterns.json 的 waves 及 aim 決定波數與模式；每波的時間由 Shoot 動畫及 ShootEnd 通知控制。

**界線與限制**　失去目標、被擊中或死亡會放棄剩餘波數並進冷卻。這裡沒有另外的每波秒數排程，也沒有每顆子彈重新追蹤玩家。

**主要實作**　[EnemyRobotRangedAIController.cpp 第 68 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.cpp#L68)。

### F085 敵人受擊動畫、硬直與閃色

**實作狀態**　遊戲已接入。

**用途與行為**　讓有效傷害有可見反應，並在受擊尚未結束時阻止 AI 接續一般行動。

**觸發與處理流程**　ApplyHitReaction 先套用共用晃動或擊退，再設定 Flash 顏色與剩餘時間。存活時轉入 Damaged，只有收到本次播放的 DamageEnd，且擊退結束並接地後，CanFinishDamage 才允許退出。

**設定與關聯**　body.hitFlashColor、hitFlashSeconds 控制閃色，enemy_robot_animations.json 控制受擊素材與 DamageEnd 時點。

**界線與限制**　敵人即使受到輕擊，也會進入自己的 Damaged 流程。致命傷略過受擊動作，直接死亡，但該次命中的閃色仍可先顯示。

**主要實作**　[EnemyRobotBase.cpp 第 237 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L237)；[EnemyRobotActionControllerBase.cpp 第 144 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.cpp#L144)。

### F086 敵人死亡、爆炸與移除

**實作狀態**　遊戲已接入。

**用途與行為**　死亡後先停用戰鬥與身體阻擋，播放死亡素材，最後產生爆炸粒子及音效再安全移除。

**觸發與處理流程**　OnDeath 停止移動聲、停用 Body/Hurt 並進 Dead。動作控制器只接受目前播放 ID 的 DeathRemove 事件，再呼叫 FinishDeath 生成 RobotExplosion 並向 ObjectManager 提出移除要求。

**設定與關聯**　死亡動畫與事件在 enemy_robot_animations.json，爆炸層在 particles.json，音效名稱在 sounds.json；具體效果更新由各管理器負責。

**界線與限制**　刪除點依賴素材事件，沒有額外倒數保底。爆炸粒子已交給 ParticleManager，因此本體移除後仍可存活到粒子壽命結束。

**主要實作**　[EnemyRobotBase.cpp 第 251 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L251)；[EnemyRobotBase.cpp 第 288 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L288)。

