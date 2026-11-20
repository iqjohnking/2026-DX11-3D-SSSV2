# 第 2 章　戰鬥規則、判定與受擊

本章對應 F026 至 F044。角色輸入先經動作規則，正式動作再產生事件與攻擊資料。劍的姿勢同步後建立 Attack Collider，碰撞系統統一收集接觸，角色決定是否扣血，CharacterBase 負責體力與受擊反應。幾何判定、攻擊生效時間及每招可命中次數是三個互相配合的機制。

主要數值在 [lucian.json](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/lucian.json)。這裡的時間與傷害僅描述固定版本資料，均可由設定變更。排他動作會限制一般移動，但前進、擊退及升空仍交給既有移動解算。碰撞系統完整流程見第 10 章，分身劍與粒子顯示見第 9 章。

精準迴避在此版本以閃避中的感測球接觸敵方攻擊成立，沒有另一組起手數幀的精準窗口。反擊則以起招時圈選的目標 ID 與事件造成多段傷害，分身劍的顯示不承擔實際命中判定。

### F026 地面旋轉攻擊

**實作狀態**　遊戲已接入。

SpinAttack 是可從輕攻擊派生的地面排他動作。開始時保存方向、建立動作時計並準備劍；更新時依 Phase.SpinTurns 旋轉角色，同時沿起招方向以 MaxSpeed 直進。旋轉與直進方向分開，避免身體每轉一圈就改變行進軌跡，結束時朝向直進方向並回到通常狀態。

目前 `actions.SpinAttack` 使用 AirAttack 素材、持續 0.8 秒、轉三圈、移速 4、傷害 5 及 Light 反應，並禁止崖邊落下。這個動作重用動畫素材，但開始條件、時間、地面位移與命中重置均有自己的實作。觸發窗口詳見 F027。 旋轉結束時會主動關閉攻擊窗口，軌跡粒子可由自己的壽命繼續淡出。

主要實作見 [LucianAction_SpinAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_SpinAttack.cpp#L12)。

### F027 長按派生旋轉攻擊

**實作狀態**　遊戲已接入。

長按由 transitions 的 attackHeld 與 holdSeconds 定義。HandleInput 每次更新累計目前規則仍符合輸入與條件的持續時間，UpdateCurrentAction 在推進原動作階段前再檢查長按規則。達到時間與窗口才開始 SpinAttack；規則列表改變或條件失效便重新計時。

目前 A、B 可在 Main 結尾以 Held 派生，沒有另設 holdSeconds；C 則在整招約 70% 至結束的窗口，要求持續 0.25 秒。因此「第三段長按」有明確秒數條件，而 A、B 的規則較寬。連續點按是否碰巧仍維持 Held 要看實際按放時序，程式使用按住訊號而非點擊次數。 同一個按住動作跨到另一招後，持續時間會依新的規則列表重新計算。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L564)。

### F028 攻擊前進距離與動畫窗口

**實作狀態**　遊戲已接入。

攻擊前進由 Phase 的 ForwardDistance、MoveStartClipRatio、MoveEndClipRatio 定義。GetAttackDistanceAt 將素材進度映射為已應前進距離，Update 比較本幀前後進度的距離差，再換成速度交給 ApplyMovement。如此進位移窗口、攻擊判定窗口及整招長度可以分別調整。

設定在 `actions.<動作>.phases`，例如 A 前進 1.2、B 前進 1、C 前進 2，目前窗口多為素材 10% 至 30%。撞牆而沒有走完的距離會直接消耗，取消時也不補完剩餘距離。這項用於指定的地面揮刀階段，空中重攻擊另以 Rise/Fall 控制垂直位移。 角色推進方向已在起招時保存，攝影機後續旋轉不會改變這次設定的前進路徑。

主要實作見 [LucianAction_AttackCommon.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackCommon.cpp#L94)。

### F029 連段輸入方向與攻擊轉向

**實作狀態**　遊戲已接入。

開始攻擊時，EnterSwordAttack 會保存有方向輸入時的世界方向，並計算從目前水平角到目標角的最短差。UpdateAttackTurnAndVelocity 在 TurnSeconds 內插值朝向，推進向量則保持保存的方向。先行輸入也保存當時方向，窗口開啟時沿該方向起招。

`actions.<動作>.turnSeconds` 控制轉向時間，0 代表立即轉向。B、C 與重攻擊使用這段轉向，A 與空中輕攻擊傳入零方向，保留起招前方。這裡沒有持續追蹤被鎖定敵人的自動追尾旋轉，鎖定瞄準與角色攻擊朝向是分開的用途。 同一招的正式開始才採用保存方向，等待窗口期間不會預先改變角色的實際朝向。

主要實作見 [LucianAction_AttackCommon.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackCommon.cpp#L17)。

### F030 先行輸入緩衝

**實作狀態**　遊戲已接入。

TryTransition 確認輸入與條件符合後，若窗口尚未打開但等待秒數在 bufferSeconds 內，就保存規則、方向及有效時間。每幀先扣除剩餘時間，TryConsumeBufferedAction 重新檢查窗口、條件與目標自身開始資格，成立時開始動作。這讓玩家能稍早按下連段或落地跳躍。

目前 A/B 的連段緩衝為 0.12 秒，部分閃避及跳躍為 0.15 秒。槽位只有一筆，新接受的請求會取代舊請求；不合規則的輸入不會任意覆蓋。動作結束、擊退、死亡、預覽等會清理紀錄，故它不構成可無限保存整串連段的佇列。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L457)。

### F031 取消與接續窗口

**實作狀態**　遊戲已接入。

接續規則可用整招或指定 Phase 的開始、結束比例定義有效窗口，並選擇末端是否排除。GetSecondsUntilWindowOpens 將比例換成該動作的有效秒數，處理尚未到達的後續階段，再由 TryTransition 判斷現在開始或先行保存。目標自身資格由 CanStartAction 另外確認。

規則位於 `actions.<動作>.transitions`。例如 A/B 在 Recovery 可接閃避或跳躍，C 在整招 80% 後才允許這些取消。Recovery 末端的普通移動取消則由 moveCancelTailSeconds 控制。Early Exit 動畫提前顯示只影響姿勢混合，沒有自動提前打開這些正式動作窗口。 同一個窗口可在開始前接受緩衝，但已超過結束位置的請求會直接拒絕。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L393)。

### F032 資料驅動的動作階段與優先順序

**實作狀態**　遊戲已接入。

角色的 ActionSettings 將一招拆成多個 Phase，各自指定動畫、播放範圍、移動參數與結束條件。控制器讀取目前規則列表，依 JSON 排列順序嘗試，第一個成功開始或被接受為緩衝的規則會結束本幀分派。非排他通常狀態使用 freeTransitions，排他狀態使用自己的 transitions。

資料在 `lucian.json.actions`、freeTransitions 與 phaseDefaults。Phase 可等動畫、時間、輸入、接地、Hold 或慢動作完成；目前合法組合仍由驗證器限制。新增資料只能表達已有的動作機制，不能藉新增一列就產生沒有 C++ 開始與更新流程的新技能。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L339)。

### F033 攻擊判定事件窗口

**實作狀態**　遊戲已接入。

EmitActionEvent 對 HitboxOn 啟用劍判定，HitboxOff 關閉窗口；一般攻擊會確認目前為有效攻擊階段、空中動作分類與接地條件。事件派發可使用階段或素材時間，單幀跨過多個事件時按順序處理。劍另保留本幀曾開啟窗口的旗標，避免同幀開關後完全遺失一次幾何判定。

事件在各動作 events，A/B 目前為 Main 的 20% 至 65%。取消、收招、落地、預覽或死亡會主動關閉判定，不必等待 HitboxOff。這個機制確保窗口生命週期，仍以當幀劍姿勢提交碰撞，沒有因此重建整段揮劍的連續軌跡。

主要實作見 [LucianAction_AnimationEvents.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp#L58)。

### F034 沿劍身建立攻擊膠囊

**實作狀態**　遊戲已接入。

LucianSword 初始化刀刃兩端的模型座標，TryGetAttackCollider 以本幀劍的世界行列轉成兩端位置，半徑再乘角色最大縮放軸。LucianCharacter 在裝備掛接更新後把膠囊同步到 Attack Collider，同時附上目前動作或蓄力等級的攻擊資料。

半徑由 `actions.<動作>.attackHitboxRadius` 或 actionDefaults 指定，刀身端點與素材綁定。未到攻擊窗口、劍姿勢尚無效，或精準反擊隱藏原劍時會停用。此膠囊描述目前刀身的位置與厚度，沒有將前一幀刀尖到本幀刀尖另作完整近戰 Sweep，快速揮動效果仍需遊戲內檢驗。

主要實作見 [LucianSword.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L166)。

### F035 近戰命中去重與旋轉重置

**實作狀態**　遊戲已接入。

LucianCharacter::OnCollision 以 ActionInstanceId 判斷是否已換招，換招時清空已命中物件 ID。敵人符合 Attack 對 Hurt、存活及敵我條件後，若 ID 已存在便略過；通過遮擋檢查才加入並呼叫 TakeHit。避免一段持續重疊每幀重複扣血。

SpinAttack 在跨過整圈邊界時清空同一份命中清單，讓每圈能重新命中。旋轉圈數及階段時間在 SpinAttack.phases。這套依動作或整圈計數，每個 HitboxOn 不會必然自動新增一次命中配額；若大幀時間跨越多圈，程式也沒有補送每一圈的所有歷史命中。 所以每圈命中配額與每幀實際幾何接觸仍是不同層次的條件。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L976)。

### F036 近戰牆壁遮擋檢查

**實作狀態**　遊戲已接入。

劍膠囊與敵人的 Hurt 重疊後，角色仍會從玩家位置到目標判定中心建立線段，將起點高度設為目標中心高度，再呼叫 RaycastStage。若地形在終點之前相交，就略過此次傷害及命中紀錄，避免膠囊伸到牆另一側便直接扣血。

此行為在近戰 OnCollision 固定執行，使用目前場景地形快取，沒有獨立可調的「穿牆攻擊」開關。它是攻擊生效前的可達性近似，檢查線段從角色本體出發，沒有完整模擬刀身沿途掃掠。精準反擊另在挑選範圍目標時做自己的遮擋檢查，見 F044。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L998)。

### F037 體力、傷害與死亡通知

**實作狀態**　遊戲已接入。

CharacterBase 集中持有 MaxHealth 與 Health，初始化時將最大體力限制為至少 1 並補滿。TakeHit 先拒絕已死亡或無效攻擊，判斷此擊是否存活、執行受擊反應，再扣血且不低於 0；有效命中通知 HitListener，致死時呼叫派生角色的 OnDeath。

玩家最大體力在 lucian.json.maxHealth，敵人各自讀其設定，攻擊傷害在 AttackSettings。基底只決定數值與通知，玩家死亡演出及敵人移除由各角色實作。IsAlive 還要求物件 Active，所以停用物件亦會失去正常受擊資格。此處沒有自動回血、護甲或暴擊公式。 致死命中同樣送出有效命中通知，外部攝影機震動也可接收最後一擊。

主要實作見 [CharacterBase.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.cpp#L41)。

### F038 敵我與中立陣營識別

**實作狀態**　遊戲已接入。

CharacterBase 的 IsEnemyOf 依 CharacterFaction 比較雙方所屬，任何一方 Neutral 都不敵對，不同非中立陣營才互相敵對。玩家的近戰碰撞、鎖定候選與精準反擊挑選目標會呼叫此判定，敵人也據此確認追蹤對象是否仍有效。

所屬由角色建立方式決定，沒有在每次受擊時依模型或鍵盤操作推斷。要注意 TakeHit 本身接受 HitInfo，沒有攻擊者參數，敵我過濾責任位於提交命中的呼叫端；直接呼叫 TakeHit 的程式仍可指定傷害。因此這是共用陣營機制並已接入遊戲，不等同全域所有傷害來源都自動安全過濾。

主要實作見 [CharacterBase.h](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.h#L18)。

### F039 輕擊模型晃動

**實作狀態**　遊戲已接入。

Attack.Strength 為 Light 時，CharacterBase 保存水平命中方向、ShakeDistance 與 ShakeSeconds。UpdateHitReaction 遞減剩餘時間，GetHitModelWorld 以衰減正弦波建立暫時位移，再與模型世界行列相乘。表現出短促受擊震動，同時保留角色物理位置。

數值由攻擊側 attack.shakeDistance、shakeSeconds 設定，玩家 A、空中輕攻擊等使用 Light。模型晃動不移動 Transform 或碰撞體，也不觸發 Lucian 的擊退動作中斷，原先動作與輸入緩衝可繼續。多次輕擊會以最新的參數重設這段晃動，並非疊加無限外力。 它只改繪製時的行列，因此不會把正在執行的碰撞查詢位置來回震動。

主要實作見 [CharacterBase.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.cpp#L60)。

### F040 中擊擊退與重擊擊飛

**實作狀態**　遊戲已接入。

Medium 與 Heavy 受擊會先停止輕擊晃動，以命中時的水平單位方向乘 KnockbackSpeed 建立外力；Heavy 再加 LaunchSpeed 作為垂直速度。CharacterMovementComponent 保留這段擊退及時間，透過正常地形解算移動，新的外力會替換前一筆。

設定由攻擊的 strength、knockbackSpeed、knockbackSeconds、launchSpeed 提供。Lucian 的 ApplyHitReaction 會對這兩種強度呼叫 OnKnockback，清理目前動作、預輸入及先行顯示，擊退有效期間拒絕新動作。角色仍可能被牆或地面擋住，因此參數速度不保證形成相同的最終位移。 擊退期間仍執行重力與接地，受擊硬直結束也不代表角色一定已回到地面。

主要實作見 [CharacterBase.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/CharacterBase.cpp#L78)。

### F041 閃避期間受傷判定停用

**實作狀態**　遊戲已接入。

UpdateCombatColliders 每幀依正式 ActionState 更新 Hurt 膠囊的啟用狀態。DashForward、DashBackward、JustEvade 及 JustEvadeAttack 都會關閉 Hurt；死亡或動畫預覽也不提交正常受傷判定。Body 判定則維持自己的用途，所以閃避仍會被地形與其他身體阻擋。

此處依整個動作狀態判斷，沒有額外讀取前幾幀或後幾幀的無敵窗口設定。它可阻止透過 Hurt 碰撞進來的正常命中，但不替 TakeHit 增加通用無敵判斷，程式直接呼叫 TakeHit 仍有不同語意。精準迴避感測器是另一個 Collider，見 F042。 結束這些狀態後，下一次同步會依新動作重新啟用可用的 Hurt 判定。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L927)。

### F042 精準迴避感測與成功判定

**實作狀態**　遊戲已接入。

角色另持有 Sensor 球體，中心取移動膠囊兩端的中點，半徑為角色膠囊半徑乘 justEvade.radiusScale，僅在前閃或後閃中啟用。ResolveCollisions 接受敵對 Attack 接觸並提高通知優先序，OnTriggerEnter 以本次 ActionInstanceId 去重，成功後通知動作控制器。

目前 `justEvade.radiusScale` 為 1，成功提示時間為 1 秒。觸發使用敵方攻擊與感測球的空間接觸，沒有另設閃避起手數幀的「完美時間窗」。同一次閃避碰到多發攻擊只啟動一次成功演出；Sensor 的球形範圍也不完全等同角色 Hurt 膠囊。 感測器不需要真的扣到玩家體力，成功判定與正常受傷流程在碰撞用途上分開。

主要實作見 [LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L963)。

### F043 精準迴避慢動作

**實作狀態**　遊戲已接入。

NotifyJustEvade 保存成功要求並設定慢動作剩餘秒數。下一輪輸入分派透過 JustEvadeSucceeded 規則開始 JustEvade，該階段依剩餘實時間進度旋轉並結束。Game 讀取玩家提供的時間倍率，將世界物件、子彈及相關遊戲更新乘以倍率，UI 與攝影機仍使用實時間。

目前 `justEvade.slowTimeScale` 為 0.2、slowSeconds 為 0.8。倒數由 realDeltaTime 減少，避免減速後連自身持續時間一起拉長。進入反擊、死亡或勝利等出口可停止剩餘慢動作。它沒有同步調整音效播放速度，也不代表程式所有系統的時鐘都一律縮放。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L234)，世界時間縮放見 [Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L338)，實時間倒數見 [LucianActionController.h](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.h#L63)。

### F044 精準迴避後的升空範圍反擊

**實作狀態**　遊戲已接入。

JustEvade 期間按下輕攻擊可開始 JustEvadeAttack，開始時停止慢動作，挑選半徑、垂直距離內的敵人並檢查地形遮擋。保存目標 ID，讓玩家與目標升空，隱藏原劍並播放分身劍演出。事件 JustEvadeAreaHit 逐次找回存活敵人並直接呼叫 TakeHit，結束時清除升空及分身狀態。

目前範圍半徑 3、垂直範圍 2、上升 5，動作長 2 秒，在 0.1、0.5、0.9、1.3、1.7 秒各造成傷害 5。候選在起招時選定，後續命中不重新檢查範圍或牆面。分身劍負責顯示，實際傷害由這份範圍事件決定。 每次事件都會重新確認保存的物件仍存在，敵人已死亡時就略過該次傷害。

主要實作見 [LucianAction_JustEvadeAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_JustEvadeAttack.cpp#L11)。

