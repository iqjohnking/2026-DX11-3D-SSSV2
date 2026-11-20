# 第十章 碰撞、地形與移動解算

本章對應 F175 至 F193，檢查版本固定為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。這裡描述幾何、規則採否、通知及角色移動四個不同責任，沒有執行遊戲或宣稱已驗證所有邊界情況。

## 系統概觀與主要流程

CollisionSystem 在幀開始保存地形及角色起始位置。物件先移動並同步自己的 Collider，子彈提交本幀路徑，之後系統收集幾何接觸。各物件先透過 ResolveCollisions 決定採否與優先度，再通知接受的接觸及子彈結果，最後解算角色身體推擠。扣血與精準迴避屬於角色規則，沒有寫入通用幾何函式。

CharacterMovementComponent 負責角色膠囊和地形的水平、垂直與接地解算。EnvironmentSurfaceQuery 提供純表面查詢，供移動、Foot IK、地面表示及近戰 AI 共用。攻擊規則見第二章，敵人見第五章，鏡頭另有專用障礙查詢，見第六章。

## 目前支援的重疊配對

下表同樣適用反向順序。未列配對沒有實作，IsCollisionSupported 可區分此情況。

| 第一種形狀 | 可配對形狀 |
| --- | --- |
| Segment | Plane、Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Plane | Sphere、Capsule、AABB、OBB |
| Sphere | Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Capsule | Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Cylinder | Cylinder |
| AABB | AABB |
| OBB | OBB |

### F175 碰撞形狀資料

**實作狀態**　遊戲已接入。

**用途與行為**　以一致的 Collider 介面表示線段、平面、球、膠囊、直立圓柱、軸平行盒、有向盒、斜坡及四邊形，讓角色、攻擊與地形能共享幾何資料。

**觸發與處理流程**　建立者設定 type 及對應形狀欄位，Collider 另持有用途、啟用狀態及唯一 ID。複製形狀內容時保留目的 Collider 的識別，移動時則轉移識別，供接觸歷史追蹤。

**設定與關聯**　尺寸與世界座標由各物件同步，地形由關卡 JSON 或 building_colliders.json 建立；此項與 F177 的用途分類互相獨立。

**界線與限制**　有形狀資料不代表所有形狀都可互相判定。Capsule、Cylinder、OBB 等各有特定幾何假設，完整配對範圍見 F176。

**主要實作**　[Collider.h 第 9 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/Collider.h#L9)。

### F176 已支援形狀組合的重疊判定

**實作狀態**　遊戲已接入。

**用途與行為**　依兩個 Collider 的形狀，分派至既有幾何函式，統一回答目前是否重疊。這是戰鬥及 Trigger 的幾何基礎。

**觸發與處理流程**　IsColliding 先排除停用形狀，再按 enum 順序交換參數，使反向配對共用分支。IsCollisionSupported 可另外查詢該配對是否存在，避免把不支援和沒有接觸混為同一意義。

**設定與關聯**　規則寫在 Collider.cpp，實際公式集中於 CollisionGeometry；沒有按 JSON 擴充任意形狀演算法的能力。

**界線與限制**　Capsule 對盒體及圓柱等部分函式採近似法。Cylinder 與 OBB、AABB 與 OBB、Ramp 與 Ramp 等配對沒有實作，回傳 false；本章表格列出目前矩陣。

**主要實作**　[Collider.cpp 第 49 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/Collider.cpp#L49)。

### F177 碰撞用途與感測器分類

**實作狀態**　遊戲已接入。

**用途與行為**　把同樣的形狀區分為移動身體、受傷範圍、攻擊範圍、地形或感測區域，讓碰撞系統只處理需要的接觸。

**觸發與處理流程**　IsContactNeeded 允許 Trigger、Body 對 Body、Attack 對 Hurt。Collider::IsTrigger 另外把 Sensor 等類型視為觸發接觸。精準迴避感測球因此能接收攻擊接近事件，同時不成為一般受傷判定。

**設定與關聯**　kind 由角色與地形建立端設定；AttackSettings 隨攻擊 Collider 提交，尺寸和用途可分開修改。

**界線與限制**　用途分類只決定是否需要接觸，不直接扣血。敵我、無敵及是否接受通知仍由各物件的 ResolveCollisions 和通知處理決定。

**主要實作**　[CollisionSystem.cpp 第 45 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L45)。

### F178 碰撞進入、持續與離開通知

**實作狀態**　遊戲已接入。

**用途與行為**　讓同一對碰撞體可以區分剛接觸、接觸持續及分離，供 Goal、感測器或其他物件實作一次性與持續效果。

**觸發與處理流程**　CollisionSystem 保存物件 ID、Collider ID 及當幀形狀快照，比對前後接觸。已真正接受並通知過的接觸才有 Stay/Exit；Notify 再轉交 OnCollision 與相應 Trigger 回呼。

**設定與關聯**　歷史由 CollisionSystem 持有，場景清除時一起清除。每個物件以自己的回呼接收，沒有集中編寫每種遊戲效果。

**界線與限制**　SweptAttack 為單幀路徑接觸，不當成跨幀持續重疊。Exit 的另一物件可能已移除，接收端需遵守事件可能沒有對象實體的契約。

**主要實作**　[CollisionSystem.cpp 第 333 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L333)。

### F179 一般重疊查詢與物件去重

**實作狀態**　共用能力已實作，未找到遊戲端直接呼叫。

**用途與行為**　提供主動詢問某形狀目前碰到哪些世界物件的能力，查詢端可以指定忽略自己及是否包含 Trigger。

**觸發與處理流程**　Overlap 收集有效世界 Collider，逐一呼叫 IsColliding。符合條件時先在結果中搜尋持有者，只有尚未出現的物件才加入，避免一個物件多個 Collider 造成重複。

**設定與關聯**　參數 ignored 與 isTriggerIncluded 控制範圍；預設包含 Trigger，查詢形狀停用時直接回傳空集合。

**界線與限制**　這是可供呼叫端使用的共用查詢介面。查詢不會推擠、扣血或發送接觸事件，也沒有建立空間樹來加速整份物件列表。

**主要實作**　[CollisionSystem.cpp 第 660 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L660)。

### F180 地形線段查詢

**實作狀態**　遊戲已接入。

**用途與行為**　取得一條有限線段最先撞到地形的位置比例，供子彈阻擋、近戰隔牆檢查、敵人攻擊視線及無人機發射口使用。

**觸發與處理流程**　RaycastStage 取得地形快取，依 Quad、OBB、AABB、Cylinder、Ramp 分派線段幾何測試，把最小 hitT 寫回。呼叫端以線段起終點插值還原位置或判斷目標是否在牆後。

**設定與關聯**　地形 Collider 必須啟用、用途為 Stage 且非 Trigger。BeginFrame 期間快取共用，初始化或編輯階段可重新收集。

**界線與限制**　這個介面是無厚度線段，並未把子彈半徑擴張到地形。攝影機使用另一個會讀物件互動設定的 RaycastCameraBlock。

**主要實作**　[CollisionSystem.cpp 第 741 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L741)。

### F181 子彈移動路徑攻擊

**實作狀態**　遊戲已接入。

**用途與行為**　把球形子彈在一幀內走過的路徑納入命中判定，降低只看終點造成高速子彈漏過角色的問題。

**觸發與處理流程**　提交端建立 SweptAttack，含 Path、Radius、攻擊資料、CanHit、OnHit 及 OnComplete。CollisionSystem 對 Hurt/Sensor 候選擴張其半徑，再做線段對球、膠囊或圓柱測試，記錄 hitT。

**設定與關聯**　無人機發射物與 BulletManager 均提交到同一系統；CanHit 由各提交端限制陣營或可接受目標。

**界線與限制**　目標使用當幀最終姿勢的形狀，沒有同時計算目標移動軌跡。只有球、膠囊與直立圓柱候選進入這個 Sweep 分支。

**主要實作**　[CollisionSystem.cpp 第 422 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L422)；[CollisionSystem.h 第 42 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.h#L42)。

### F182 比較子彈的地形與角色命中順序

**實作狀態**　遊戲已接入。

**用途與行為**　防止子彈在本幀已撞到牆，卻仍對同一路徑更後方的角色造成傷害。

**觸發與處理流程**　提交端先用 RaycastStage 得到 IsHitStage 和 StageT。CollisionSystem 計算角色 hitT 後，若 hitT 大於或等於 StageT 就排除。兩者使用同一條 Path 的比例，無須在判定時重查地形。

**設定與關聯**　地形結果是 SweptAttack 的明確輸入契約；DroneProjectile 與 BulletManager 亦依這份結果決定回收及命中特效。

**界線與限制**　目前地形只測中心線，角色測試有擴張半徑，因此對牆角或薄邊緣的外觀接觸仍有近似誤差。相同位置時地形優先。

**主要實作**　[CollisionSystem.cpp 第 504 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L504)。

### F183 子彈選擇最近有效受傷目標

**實作狀態**　遊戲已接入。

**用途與行為**　讓一般子彈在一幀穿過多個角色時，只對最先接受命中的目標造成傷害，避免無意形成貫穿攻擊。

**觸發與處理流程**　收集各物件的採否結果後，CollisionSystem 逐顆掃描 pendingBySweep，找雙方都接受且非 Trigger 的最小 HitT。其他傷害命中被拒絕，位於首個命中之後的 Sensor 也被排除。

**設定與關聯**　先有各物件防禦、陣營及無敵的判斷，再選最近有效 Hurt，所以被拒絕的候選不會消耗該顆子彈。

**界線與限制**　同一距離的目標以物件 ID 穩定決定先後。這個策略沒有子彈穿透次數設定，若需要貫穿規則須另行改動。

**主要實作**　[CollisionSystem.cpp 第 584 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L584)。

### F184 接觸採否與通知優先序

**實作狀態**　遊戲已接入。

**用途與行為**　將幾何接觸、遊戲規則判斷與實際效果依序完成，使先處理的回呼不會改掉同幀尚未決定的幾何結果。

**觸發與處理流程**　Update 先複製 Collider 並收集所有接觸，再為每個物件建立事件列表，呼叫 ResolveCollisions 填入 IsAccepted 與 Priority。雙方接受後才通知，Exit 先行，其餘依雙方較高優先度穩定排序。

**設定與關聯**　精準迴避使用較高優先度；普通物件可採預設接受。OnHit、OnComplete 則在此輪接觸決定後呼叫。

**界線與限制**　這是單幀規則排程，沒有回滾整個遊戲世界。已採用的通知不因較早回呼要求移除而任意取消，與舊 README 的歷史描述有所差異。

**主要實作**　[CollisionSystem.cpp 第 545 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L545)。

### F185 角色水平推擠與位移分配

**實作狀態**　遊戲已接入。

**用途與行為**　處理角色身體互相重疊及一幀互換位置的情況，避免玩家與敵人直接穿過彼此。

**觸發與處理流程**　BeginFrame 保存起始位置；ResolveBodyPushes 以 X 軸排序篩候選、檢查高度重疊與水平圓周，最多迭代八次。修正量經 ConstrainBodyPush 限制地形，再一次套用到各角色並同步裝備。

**設定與關聯**　bodyPushWeight 來自各角色 movement。零值不分得正權重接觸的修正，兩者都為零則撤銷自己接觸後的移動。

**界線與限制**　盤點修正。正權重直接按 weight 比例分配修正，較大值在公式中會移動較多。編輯器提示卻稱較大較不易被推，兩者存在靜態不一致，未經執行驗證。

**主要實作**　[CollisionSystem.cpp 第 112 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/CollisionSystem.cpp#L112)；[CharacterMovementComponent.cpp 第 597 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L597)。

### F186 角色膠囊水平阻擋與滑牆

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色的水平要求速度受到平台、圓柱及斜坡側面的限制，同時保留沿牆面滑行的分量。

**觸發與處理流程**　ResolveHorizontalMovement 先預計位移並嘗試跨段差；若撞牆，把接觸法線投影到水平面，再移除朝牆的速度分量。用剩餘速度重算位移，必要時以穿入深度與 SkinWidth 再推出。

**設定與關聯**　角色膠囊依模型界限與 Transform 建立，地形來自 StageCollisionData。攻擊前進、閃避與一般移動均可沿用此入口。

**界線與限制**　這是角色專用的運動解算，沒有剛體角速度、摩擦材質或動量交換。接觸近似品質會受幾何形狀及細分時間步影響。

**主要實作**　[CharacterMovementComponent.cpp 第 395 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L395)。

### F187 垂直移動、地面與天花板碰撞

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色落在表面、向上跳時被天花板阻擋，並在垂直位移後處理側壁穿入。

**觸發與處理流程**　ResolveVerticalMovement 先累加垂直位移，向上時檢查天花板並清零垂直速度；下降時從地面、平台與可走斜坡找高度，把角色放到選定表面並設為接地。

**設定與關聯**　此流程共用 Collider 幾何與表面查詢，天花板間距及容許高度是演算法常數；動作可另要求特定垂直速度。

**界線與限制**　這套高度處理按已支援地形形狀運作，沒有任意三角網格碰撞。實際跨負高度平台等邊界情況，仍需在遊戲內另做確認。

**主要實作**　[CharacterMovementComponent.cpp 第 451 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L451)。

### F188 重力與接地探測

**實作狀態**　遊戲已接入。

**用途與行為**　統一維護角色垂直速度及目前是否站在地面，供跳躍、落地動畫、AI 與 Foot IK 判斷。

**觸發與處理流程**　Update 在可受重力時以 Gravity 乘細分時間累加 Y 速度；UpdateGroundProbe 在未上升且尚未接地時搜尋腳邊上下範圍，取有效最高表面並清零 Y 速度。每幀另記錄剛落地事件。

**設定與關聯**　Gravity 來自各角色 movement；接地探測距離與碰撞皮層由 MovementStep 的固定常數定義。

**界線與限制**　初始化時首次接地不當作落地事件。滯空速度覆寫為零時會略過一般吸地，擊退則可優先解除該覆寫並繼續重力。

**主要實作**　[CharacterMovementComponent.cpp 第 514 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L514)；[CharacterMovementComponent.cpp 第 668 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L668)。

### F189 低段差跨越

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色在不跳躍的情況下跨上或跟隨高度差較小的平台，減少腳尖碰到低障礙就完全停止的情況。

**觸發與處理流程**　水平位移時 TryStepMovement 從原高度上下 kMaxStepHeight 搜尋表面，確定高度差可接受後暫時抬升或下降，再檢查側壁及上方空間；失敗時恢復水平預計位置。

**設定與關聯**　目前 kMaxStepHeight 為 0.3，平台及斜坡一般使用複數支持點，低段差與圓柱具有較寬鬆的支撐特例。

**界線與限制**　盤點修正。README 歷史章節寫過 0.1，目前 Header 常數是 0.3。這是角色位移補正，沒有自動生成抬腳跨階的動畫。

**主要實作**　[CharacterMovementComponent.cpp 第 351 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L351)；[CharacterMovementComponent.h 第 16 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.h#L16)。

### F190 可走斜坡跟隨與陡坡滑落

**實作狀態**　遊戲已接入。

**用途與行為**　讓角色貼合可行走斜坡，遇到過陡表面時沿下坡方向滑落，避免站在近乎垂直的斜面。

**觸發與處理流程**　FindWalkableRampGround 依法線及支持點判斷可走表面。ApplySteepRampSlide 對過陡且接近腳下的斜坡，把向下向量投影到面上，轉成滑落速度，再使用同一水平與垂直解算。

**設定與關聯**　目前法線常數分別含 cos45° 的接地門檻及 cos50° 的陡坡門檻，滑落速度為程式固定值；查詢使用 Ramp 幾何。

**界線與限制**　盤點修正。README 歷史中的 65 度描述與目前常數不同。這套邏輯沒有一般材質摩擦係數，也未將所有任意網格當成斜坡。

**主要實作**　[CharacterMovementComponent.cpp 第 552 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L552)。

### F191 物理細分時間步

**實作狀態**　遊戲已接入。

**用途與行為**　在幀時間較長時將角色位移拆成多次小步，降低直接跨過牆壁、天花板或落腳表面的風險。

**觸發與處理流程**　Update 把可積分的時間限制在 0.25 秒，依 1/120 秒上限計算步數，每一步重新執行水平、垂直、斜坡與接地處理。擊退衰減與回軌修正也在子步中計算。

**設定與關聯**　kMaximumFrameSeconds 與 kPhysicsStepSeconds 是程式演算法常數。動作、動畫及世界時間仍由外層更新安排。

**界線與限制**　此項是角色運動的細分，沒有把整個遊戲改為固定更新率；超過 0.25 秒的時間不會全部補算，也不能保證所有極高速與薄牆情形完全不穿透。

**主要實作**　[CharacterMovementComponent.cpp 第 758 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L758)。

### F192 動作期間的崖邊限制

**實作狀態**　遊戲已接入。

**用途與行為**　讓指定的接地動作在前方沒有支撐時停止前進，避免攻擊推進等位移把角色直接送下懸崖。

**觸發與處理流程**　Update 接受 canFallOffLedge。禁止落下且原本接地時，完成小步後再往移動方向前探 0.15，若接地探測失敗，就撤銷該小步的位置、速度與滑坡速度並維持接地。

**設定與關聯**　動作 Phase 的 IsLedgeFallAllowed 經動作移動流程傳入；擊退或受控升空時可強制允許離邊。

**界線與限制**　這是預測點的支撐判斷，不包含攀緣、抓邊或翻越。一般移動是否允許掉落由呼叫端決定，沒有對所有移動無條件套用。

**主要實作**　[CharacterMovementComponent.cpp 第 764 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterMovementComponent.cpp#L764)。

### F193 共用表面高度與法線查詢

**實作狀態**　遊戲已接入。

**用途與行為**　在指定 XZ 與高度範圍內找出最高有效上表面，供腳部 IK、著地點、AI 探路及角色支撐共用。

**觸發與處理流程**　FindSurface 遍歷 WalkableSurfaces、Platforms 及 Ramps，對四邊形、OBB、直立圓柱與斜坡計算位置、Height、Normal。建築的盒與斜坡先轉成同一組地形資料，因此不用另寫查詢。

**設定與關聯**　呼叫端給 minY、maxY 及最低法線 Y。關卡簡單地形由配置建立，建築複合形狀另由 building_colliders.json 指定。

**界線與限制**　它回傳可查到的上表面，沒有骨架或角色狀態，也沒有任意模型三角形查詢。多點支持是另外的輔助函式，FindSurface 本身使用指定位置。

**主要實作**　[EnvironmentSurfaceQuery.cpp 第 84 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Collision/EnvironmentSurfaceQuery.cpp#L84)；[StageBuildingCollisionLoader.cpp 第 59 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Terrain/StageBuildingCollisionLoader.cpp#L59)。

