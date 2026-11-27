# 第 1 章　玩家動作與戰鬥

每幀由 `LucianCharacter::UpdateFrame()` 讀輸入，`LucianActionController` 依 JSON 規則選動作並推進，位移交給 `CharacterMovementComponent`，姿勢交給動畫控制器，最後同步劍與判定。數值都在 [lucian.json](../../../assets/settings/lucian.json)。

## 1.1 待機、慢走、慢跑、跑步

沒有排他動作時，`UpdateLocomotionState()` 依「有無方向、是否接地、Walk／Run 請求」選 Idle、CombatIdle、Walk、Jog、Run。攻擊會把角色切成 Combat 模式，連續戰鬥待機 3 秒後自動收劍回 Normal。

- **使用技巧**：狀態機（一般狀態與排他動作分開）；速度以「起步速度 → 加速度 → 最高速度」逐幀逼近；轉向用每秒最大角速度限制，並依轉角降低速度，讓移動畫出弧線；反向輸入時保留上次轉向符號避免抖動。
- **設定**：`actions.Idle/CombatIdle/Walk/Jog/Run` 的 startSpeed、maxSpeed、acceleration、deceleration、turnDegreesPerSecond、minimumTurnSpeedScale。
- **搖桿**：左搖桿推量小於 0.35（死區 0.08 以外）視為 Walk 請求，其餘為 Jog（兩段切換，不隨推量線性變速）；按住 Dash 時不套用。門檻為 `LucianCharacter.cpp` 的 `kStickWalkMaxTilt`。
- **限制**：目前只有 Walk 有起步加速，Jog、Run 起步即最高速。
- **實作**：[LucianAction_Locomotion.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp)

## 1.2 跑步中 180 度轉身

跑步方向記憶（0.25 秒）仍有效時輸入反方向，會播放 RunTurn180。角色的位移與轉向直接取自動畫。

- **使用技巧**：向量內積判斷「是否反向」；Root Motion（從 Hips 骨骼取出位移與 Yaw，交給角色移動，再從姿勢扣回，避免位移算兩次，詳見 5.3）。
- **設定**：`actions.Run.directionMemorySeconds`、`actions.RunTurn180.directionDot`。
- **實作**：[LucianAction_RunTurn.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_RunTurn.cpp)

## 1.3 閃避

有方向時前閃、沒方向時後閃（空中也一樣，AirDashForward／AirDashBackward）。長度：一定先衝完最短長度 `minDurationSeconds`（四種都是 0.45 秒），之後只有「衝刺鍵按著」而且「推著方向」才會延長，最長到 Main 階段長度 0.7 秒；途中放開任一個就減速收尾，再按回去也不會再延長。所以點按衝刺、或長按但不推方向，都只有短衝刺。後閃是不推方向觸發的，衝完最短段前推方向並按著，也能延長。

衝刺攻擊：地面閃避（前後都算）途中按攻擊，直接取消閃避，播 AttackA 的動作但往角色面向衝出 `dashAttackDistance`（前閃 3、後閃 5），在整段揮刀動畫（約 0.43 秒）內走完，速度用三次曲線從「閃避速度在攻擊方向的分量」漸變到 0（`GetDashAttackDistanceAt`）：前閃是順著衝刺的勢頭踏出再減速；後閃因為原本往後移，會先往後滑一點停住、再往前蹬出加速，不會一下子全速往前飛。不使用 AttackA 的前進窗（`moveEndClipRatio` 那段只有約 0.1 秒，3～5 的距離會全速一閃而過）；之後的連段照 AttackA（接 AttackB）。閃避結束後（煞車、跑步中）按攻擊是普通 AttackA。空中閃避途中按攻擊接一般空中攻擊。

無敵只在最短那一段：Hurt 判定關閉、地面閃避的精準迴避判定開啟；延長的部分會正常受傷。Body 判定一直保留，所以仍會被牆擋住。收尾：有方向接跑步（空中接空中移動）；沒方向時前閃接煞車（RunToStop）、後閃接站立、空中直接落下。

- **使用技巧**：速度曲線以 SmoothStep 做「加速 → 等速 → 減速」；每幀取區間中點取樣速度，跨過結束點時按比例縮小，避免最後一幀多走；無敵用「關閉 Hurt Collider」而不是在扣血處加判斷。長度規則四種閃避共用 `UpdateDashLength`，無敵判斷是 `IsDashInvincible`。
- **設定**：`actions.DashForward/DashBackward/AirDashForward/AirDashBackward` 的 maxSpeed、accelerationSeconds、decelerationSeconds、minDurationSeconds（最短長度＝無敵長度）、Main 階段長度（目前 12、0.08、0.18、0.45、0.7 秒）。
- **實作**：[LucianAction_Dash.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp)

## 1.4 跳躍、空中移動與落地

地面跳與二段跳都只「提出一次垂直初速請求」，由移動元件在下一次更新套用，接地時恢復二段跳次數。空中水平移動沿用當前步態，但速度上限取 `AirIdle.maxSpeed`。離地進 AirIdle，接地當幀進 Land。

- **使用技巧**：請求式起跳（輸入處理與物理積分分開，避免同幀重複積分）；落地判定以移動元件的實際接地結果為準，不靠高度或動畫時間猜；落地前 0.15 秒的跳躍輸入會被緩衝。
- **設定**：`actions.JumpStart/DoubleJump.jumpVelocity`（8.5）、`actions.AirIdle.maxSpeed`、`actions.Land.phases`、`movement.gravity`。
- **實作**：[LucianAction_Locomotion.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp)

## 1.5 輕攻擊連段與旋轉攻擊

地面輕攻擊 A → B → C 三段；A、B 有收招階段，收招尾段可用移動取消。空中輕攻擊帶小跳與自轉，每次小跳升力乘衰減係數。A、B 揮刀結尾或 C 後段長按輕攻擊（C 需 0.25 秒）會派生 SpinAttack：角色自轉三圈並沿起招方向直進，每轉一圈可重新命中。

- **使用技巧**：連段完全由 JSON 的 transitions 描述（輸入、窗口、目標動作）；長按派生用「規則持續符合的累計時間」判定；旋轉攻擊把「身體自轉」與「前進方向」分開保存。
- **設定**：`actions.AttackA/B/C/AirAttack/SpinAttack` 的傷害、反應強度、前進距離、transitions、holdSeconds、spinTurns、hopDecay。
- **限制**：A 段固定朝起招時的角色前方，不向輸入方向轉身。
- **實作**：[LucianAction_AttackA.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackA.cpp)、[AttackB](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackB.cpp)、[AttackC](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackC.cpp)、[AirAttack](../../../Source/Object/Character/Lucian/Action/LucianAction_AirAttack.cpp)、[SpinAttack](../../../Source/Object/Character/Lucian/Action/LucianAction_SpinAttack.cpp)

## 1.6 重攻擊、蓄力與空中重攻擊

地面重攻擊先 Charge 再 Main。按住期間累計蓄力秒數，放開時挑選達標的最高蓄力等級，整組覆寫傷害、擊退與反應強度。

蓄滿（`chargeLevels` 的 1.5 秒）的那一刻播 JustEvade 音效（暫借）與柔光閃光（`HeavyChargeFull`）。蓄滿放開是「居合」：維持蓄力姿勢（動畫停在 20%）以 `rushSpeed`（22）滑向鎖定中的敵人，沒鎖定就滑向畫面上可鎖定的候選；距離剩 `rushStopDistance`（1.8）時轉入揮刀。沒有敵人就往正面滑 `rushMaxDistance`（9）；以時間計，撞牆也不會卡住。滑行中無敵、沿路留下氣流殘影（`rushEffect` = `HeavyRushTrail`，揮刀時停止），放開時敵人已在 1.8 以內就直接揮刀。蓄滿的命中停頓是 0.28 秒（攻擊設定的 `hitStopSeconds`，0 表示沿用 hit_stop.json 的強度共通值）。沒蓄滿放開維持原樣。實作：`LucianAction_HeavyAttack.cpp` 的 `BeginHeavyRush`／`UpdateHeavyRushVelocity`／`IsHeavyRushArrived`。空中重攻擊分 Rise、Hover、Fall、Landing 四階段，接地優先於時間。

- **使用技巧**：動畫停格（holdClipRatio）表現蓄力姿勢；蓄力等級是資料表（minSeconds → 攻擊資料）而不是連續公式；Rise 用 SmoothStep 把指定高度分配成垂直速度。
- **設定**：`actions.HeavyAttack.chargeLevels`（目前 1.5 秒一級）、`actions.AirHeavyAttack` 的上升高度、時間、下降速度。
- **實作**：[LucianAction_HeavyAttack.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_HeavyAttack.cpp)、[LucianAction_AirHeavyAttack.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_AirHeavyAttack.cpp)

## 1.7 資料驅動的動作規則

一招由多個 Phase 組成，各自指定動畫、播放範圍、位移與結束條件。接續規則依 JSON 排列順序嘗試，第一條成立就採用。窗口未開但在緩衝秒數內的輸入會先存起來，窗口一開就執行。攻擊的前進距離依動畫進度分配，起招時保存輸入方向，並在 turnSeconds 內轉過去。

- **使用技巧**：資料驅動（動作、階段、接續、取消窗口全在 JSON）；先行輸入緩衝（單一槽位，新請求取代舊請求）；「位移窗口」、「判定窗口」、「取消窗口」各自獨立，可分開調整；轉向取最短角差後插值。
- **設定**：`actions.<動作>.phases`、`transitions`、`freeTransitions`、`bufferSeconds`、`moveCancelTailSeconds`、`turnSeconds`。
- **限制**：JSON 只能組合已有的 C++ 動作，不能憑空新增技能。撞牆沒走完的前進距離不補。
- **實作**：[LucianActionController.cpp](../../../Source/Object/Character/Lucian/Action/LucianActionController.cpp)、[LucianAction_AttackCommon.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackCommon.cpp)

## 1.8 劍的攻擊判定與命中

動作事件 HitboxOn／HitboxOff 開關判定。判定形狀是沿刀身兩端建立的膠囊，每幀跟著手部骨骼姿勢更新。命中後記錄敵人 ID，同一招不重複扣血。扣血前再從玩家往目標拉一條線段，中間有地形就不算命中。

- **使用技巧**：膠囊（Capsule）碰撞體掛在武器骨骼姿勢上；命中去重用「動作實例 ID + 已命中 ID 集合」；隔牆檢查用對地形的射線（線段）查詢 `RaycastStage`。
- **設定**：`actions.<動作>.events`（HitboxOn／Off 的時間）、`attackHitboxRadius`。
- **限制**：判定只看當幀刀身位置，沒有把前後兩幀之間做掃掠，極快的揮刀可能漏判。
- **實作**：[LucianAction_AnimationEvents.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp)、[LucianSword.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSword.cpp)、[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)

## 1.9 體力、陣營與受擊反應

`CharacterBase` 管體力、扣血與死亡通知，陣營決定敵我。受擊依強度分三種：Light 只讓模型晃動、Medium 擊退、Heavy 擊退加擊飛。

- **使用技巧**：輕擊晃動只改「繪製用的世界矩陣」（衰減正弦波），不動 Transform 與碰撞體；擊退是交給移動元件的外力，仍走地形解算，所以會被牆擋住。
- **設定**：玩家 `maxHealth`；攻擊側的 strength、shakeDistance、shakeSeconds、knockbackSpeed、knockbackSeconds、launchSpeed。
- **限制**：沒有回血、護甲、暴擊。敵我過濾在提交命中的呼叫端做，`TakeHit` 本身不檢查攻擊者。
- **死亡演出**：玩家死亡時關閉輸入與所有判定，播放死亡動畫，身體緩緩上升、定時發出光圈，最後以 Alpha Dither 淡出，結束後交給關卡流程進入 Game Over。 [LucianAction_Dead.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Dead.cpp)
- **實作**：[CharacterBase.cpp](../../../Source/Object/Character/CharacterBase.cpp)

## 1.10 精準迴避、慢動作與反擊

閃避中另有一顆感測球，碰到敵方攻擊就算精準迴避成功，世界進入慢動作。慢動作期間按輕攻擊發動升空範圍反擊：起招時以主角為中心開一次範圍判定，被抓到的敵人與主角在 `riseSeconds`（0.2 秒）內一口氣升到 `riseHeight`，之後一起停在空中直到動作結束；動作（1.8 秒）期間 `invisibleSeconds`（1.8 秒）主角隱形，依 `HitboxOn`／`HitboxOff` 事件開關同一個範圍判定五次，判定內的敵人都會受到攻擊。動作結束後主角直接回到一般的空中狀態（空中待機姿勢、受重力落下、可以操作），敵人則再浮 `enemyHoldSeconds`（0.6 秒），這段可用一般的空中輕攻擊／空中重攻擊接上。

- **使用技巧**：Sensor 碰撞體（只收接觸通知、不扣血）；時間縮放（世界用 gameDeltaTime，倒數、UI 與鏡頭用 realDeltaTime，慢動作不會拖長自己）；反擊的範圍判定是一般的 Attack 碰撞體（圓柱），命中走與劍相同的 `OnCollision`（敵我判斷、射線遮擋、命中記錄）；每次 `HitboxOn` 清除命中記錄，所以五段都能命中同一敵人。
- **設定**：`justEvade.radiusScale`、`slowTimeScale`（0.2）、`slowSeconds`（0.8）、`justEvadeAttack` 的 `radius`、`verticalRange`、`riseHeight`、`riseSeconds`、`invisibleSeconds`，以及 `actions.JustEvadeAttack` 的事件時間與 transitions（接空中攻擊的時段）。
- **限制**：成功條件是空間接觸，沒有「起手幾幀內」的時間窗。分身劍只是演出，傷害來自範圍判定（見 7.5）。
- **實作**：[LucianAction_JustEvadeAttack.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_JustEvadeAttack.cpp)、[Game.cpp](../../../Source/Core/Game.cpp)
