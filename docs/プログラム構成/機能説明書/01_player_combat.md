# 第 1 章　玩家動作與戰鬥

每幀由 `LucianCharacter::UpdateFrame()` 讀輸入，`LucianActionController` 依 JSON 規則選動作並推進，位移交給 `CharacterMovementComponent`，姿勢交給動畫控制器，最後同步劍與判定。數值都在 [lucian.json](../../../assets/settings/lucian.json)。

## 1.1 待機、慢走、慢跑、跑步

沒有排他動作時，`UpdateLocomotionState()` 依方向輸入、接地狀態與走路或跑步請求，選擇 Idle、CombatIdle、Walk、Jog 或 Run。攻擊會進入 Combat 模式。戰鬥待機達到設定時間後，角色收劍並回到 Normal 模式。

- **使用技巧**：狀態機（一般狀態與排他動作分開）；速度以「起步速度 → 加速度 → 最高速度」逐幀逼近；轉向用每秒最大角速度限制，並依轉角降低速度，讓移動畫出弧線；反向輸入時保留上次轉向符號避免抖動。
- **設定**：`actions.Walk`、`actions.Jog`、`actions.Run`、`actions.CombatIdle`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **搖桿**：左搖桿推量小於 0.35（死區 0.08 以外）視為 Walk 請求，其餘為 Jog（兩段切換，不隨推量線性變速）；按住 Dash 時不套用。門檻為 `LucianCharacter.cpp` 的 `kStickWalkMaxTilt`。
- **限制**：目前只有 Walk 有起步加速，Jog、Run 起步即最高速。
- **實作**：[LucianAction_Locomotion.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp)

## 1.2 跑步中 180 度轉身

跑步方向記憶仍有效時，輸入反方向會播放 `RunTurn180`。角色的位移與轉向直接取自動畫。

- **使用技巧**：向量內積判斷「是否反向」；Root Motion（從 Hips 骨骼取出位移與 Yaw，交給角色移動，再從姿勢扣回，避免位移算兩次，詳見 5.3）。
- **設定**：`actions.Run.directionMemorySeconds`、`actions.RunTurn180.directionDot`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **實作**：[LucianAction_RunTurn.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_RunTurn.cpp)

## 1.3 閃避

有方向輸入時前閃，沒有方向輸入時後閃，空中也用同樣的規則。閃避至少持續到最短時間，之後只有同時按住閃避鍵並持續輸入方向，才會延長到 Main 階段上限。途中放開任一項就開始減速，再按回去也不會延長。

地面閃避期間輸入輕攻擊會接 `AttackA`，並在揮刀階段走完對應的 `dashAttackDistance`。前閃接攻擊會承接原本的速度再減速，後閃接攻擊則先消掉後退的速度再向前踏出。閃避結束後接普通 `AttackA`，空中閃避期間則接空中輕攻擊。

無敵只在最短那一段：Hurt 判定關閉、地面閃避的精準迴避判定開啟；延長的部分會正常受傷。Body 判定一直保留，所以仍會被牆擋住。收尾：有方向接跑步（空中接空中移動）；沒方向時前閃接煞車（RunToStop）、後閃接站立、空中直接落下。

- **使用技巧**：速度曲線以 SmoothStep 做「加速 → 等速 → 減速」；每幀取區間中點取樣速度，跨過結束點時按比例縮小，避免最後一幀多走；無敵用「關閉 Hurt Collider」而不是在扣血處加判斷。長度規則四種閃避共用 `UpdateDashLength`，無敵判斷是 `IsDashInvincible`。
- **設定**：`actions.DashForward`、`actions.DashBackward`、`actions.AirDashForward`、`actions.AirDashBackward`、`minDurationSeconds`、`dashAttackDistance`、`phases[].durationSeconds`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **實作**：[LucianAction_Dash.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp)

## 1.4 跳躍、空中移動與落地

地面跳與二段跳都只「提出一次垂直初速請求」，由移動元件在下一次更新套用，接地時恢復二段跳次數。空中水平移動沿用當前步態，但速度上限取 `AirIdle.maxSpeed`。離地進 AirIdle，接地當幀進 Land。

- **使用技巧**：請求式起跳（輸入處理與物理積分分開，避免同幀重複積分）；落地判定以移動元件的實際接地結果為準，不靠高度或動畫時間猜；落地前的跳躍輸入會依接續規則暫存。
- **設定**：`actions.JumpStart.jumpVelocity`、`actions.DoubleJump.jumpVelocity`、`actions.AirIdle.maxSpeed`、`actions.Land.phases`、`movement.gravity`、`transitions[].bufferSeconds`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **實作**：[LucianAction_Locomotion.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp)

## 1.5 輕攻擊連段與旋轉攻擊

地面輕攻擊依序為 A → B → C。A、B 段若只有移動輸入，要等收招階段結束才回到一般移動。空中輕攻擊會小幅跳起，連續攻擊時上升量會遞減。長按輕攻擊派生 `SpinAttack` 的條件由各動作的接續規則決定。旋轉期間每次重新開啟攻擊判定窗，都能再次命中同一個敵人。

- **使用技巧**：連段完全由 JSON 的 transitions 描述（輸入、窗口、目標動作）；長按派生用「規則持續符合的累計時間」判定；旋轉攻擊把「身體自轉」與「前進方向」分開保存。
- **設定**：`actions.AttackA`、`actions.AttackB`、`actions.AttackC`、`actions.AirAttack`、`actions.SpinAttack`、`transitions`、`holdSeconds`、`spinTurns`、`hopDecay`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：A 段固定朝起招時的角色前方，不向輸入方向轉身。
- **實作**：[LucianAction_AttackA.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackA.cpp)、[AttackB](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackB.cpp)、[AttackC](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackC.cpp)、[AirAttack](../../../Source/Object/Character/Lucian/Action/LucianAction_AirAttack.cpp)、[SpinAttack](../../../Source/Object/Character/Lucian/Action/LucianAction_SpinAttack.cpp)

## 1.6 重攻擊、蓄力與空中重攻擊

地面重攻擊從 `Charge` 進入 `Main`。放開按鍵時，採用已達成的最高蓄力等級。蓄滿時以音效與閃光提示。

蓄力後突進時，若有[鎖定目標](#111-鎖定的取得維持與解除)，就朝目標前進，進入停止距離後揮刀。未鎖定時以突進開始當下的移動輸入決定方向，沒有輸入就朝正面突進。最大距離會依速度換算成時間上限，撞牆時也會在時間到後揮刀。突進期間無敵，氣流軌跡在揮刀開始時停止。

空中重攻擊依序經過 Rise、Hover、Fall、Landing。若已接地，優先進入落地階段。

- **使用技巧**：蓄力姿勢停在指定的動畫播放位置，上升高度以 SmoothStep 分配。有設定技能專屬的命中停頓時採用該值，否則依攻擊強度取共用值。
- **設定**：`actions.HeavyAttack.chargeLevels[].minSeconds`、`rushSpeed`、`rushStopDistance`、`rushMaxDistance`、`rushEffect`、`actions.AirHeavyAttack`、`attack.hitStopSeconds`（`lucian.json`）。`heavyHitStopSeconds`（`hit_stop.json`）。[第 13 章](13_settings_data.md)
- **實作**：[地面重攻擊](../../../Source/Object/Character/Lucian/Action/LucianAction_HeavyAttack.cpp) · [空中重攻擊](../../../Source/Object/Character/Lucian/Action/LucianAction_AirHeavyAttack.cpp)

## 1.7 資料驅動的動作規則

一招由多個 Phase 組成，各自指定動畫、播放範圍、位移與結束條件。接續規則依 JSON 排列順序嘗試，第一條成立就採用。窗口未開但在緩衝秒數內的輸入會先存起來，窗口一開就執行。攻擊的前進距離依動畫進度分配，起招時保存輸入方向，並在 turnSeconds 內轉過去。

- **使用技巧**：資料驅動（動作、階段、接續、取消窗口全在 JSON）；先行輸入緩衝（單一槽位，新請求取代舊請求）；「位移窗口」、「判定窗口」、「取消窗口」各自獨立，可分開調整；轉向取最短角差後插值。
- **設定**：`actions.<動作名>.phases`、`transitions`、`freeTransitions`、`bufferSeconds`、`turnSeconds`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：JSON 只能組合已有的 C++ 動作，不能憑空新增技能。撞牆沒走完的前進距離不補。
- **實作**：[LucianActionController.cpp](../../../Source/Object/Character/Lucian/Action/LucianActionController.cpp)、[LucianAction_AttackCommon.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_AttackCommon.cpp)

## 1.8 劍的攻擊判定與命中

`HitboxOn`／`HitboxOff` 開關攻擊判定窗。`LucianCharacter` 依類型選用劍身膠囊、旋轉攻擊範圍或反擊範圍。動作中斷時會關閉判定。同一幀內開啟又關閉的判定窗仍會參與該幀的碰撞判定。

- **使用技巧**：劍身判定依手部姿勢更新，命中後記錄目標以免同一判定窗重複扣血。範圍攻擊重新開窗時會清空命中記錄，因此多段攻擊可以再次命中同一目標。地形擋住的敵人不算命中。
- **設定**：`actions.<動作名>.events`、`attackHitboxRadius`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：劍身判定使用當幀的姿勢，不做跨幀掃掠。
- **實作**：[動作事件](../../../Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp) · [攻擊判定窗與命中](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)

## 1.9 體力、陣營與受擊反應

`CharacterBase` 管體力、扣血與死亡通知，陣營決定敵我。受擊依強度分三種：Light 只讓模型晃動、Medium 擊退、Heavy 擊退加擊飛。

- **使用技巧**：輕擊晃動只改「繪製用的世界矩陣」（衰減正弦波），不動 Transform 與碰撞體；擊退是交給移動元件的外力，仍走地形解算，所以會被牆擋住。
- **設定**：`maxHealth`、`attack.strength`、`shakeDistance`、`shakeSeconds`、`knockbackSpeed`、`knockbackSeconds`、`launchSpeed`（`lucian.json`、`enemy_robot.json`、`enemy_robot_ranged.json`）。[第 13 章](13_settings_data.md)
- **限制**：沒有回血、護甲、暴擊。敵我過濾在提交命中的呼叫端做，`TakeHit` 本身不檢查攻擊者。
- **死亡演出**：玩家死亡時關閉輸入與所有判定，播放死亡動畫，身體緩緩上升、定時發出光圈，最後以 Alpha Dither 淡出，結束後交給關卡流程進入 Game Over。 [LucianAction_Dead.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Dead.cpp)
- **實作**：[CharacterBase.cpp](../../../Source/Object/Character/CharacterBase.cpp)

## 1.10 精準迴避、慢動作與反擊

閃避中的感測碰撞體接觸敵方攻擊時，觸發精準迴避，世界進入慢動作。慢動作期間輸入輕攻擊，反擊起手當幀會開啟浮空範圍判定，讓範圍內的敵人與主角一起升空。主角隱形期間由分身劍負責演出，傷害由 `HitboxOn`／`HitboxOff` 開關的範圍判定造成。

反擊自然結束或接續其他攻擊時，敵人會依原定時間落下。主角因擊退或死亡中斷時，立即解除這次反擊造成的敵人浮空。反擊自然結束後，主角回到受重力影響的普通空中狀態。

- **使用技巧**：浮空與傷害使用不同用途的判定。每次開啟傷害判定窗都會清空命中記錄，同一個敵人可以受到多段傷害。世界使用遊戲時間，慢動作倒數、HUD 與鏡頭使用實時間。
- **設定**：`justEvade.radiusScale`、`justEvade.slowTimeScale`、`justEvade.slowSeconds`、`actions.JustEvadeAttack.lift` 下的 `radius`、`verticalRange`、`riseHeight`、`riseSeconds`、`invisibleSeconds`、`enemyFallSeconds`，以及反擊動作的 `phases[].durationSeconds`、`events`、`transitions`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：精準迴避由感測碰撞體與敵方攻擊是否接觸決定。分身劍只負責演出。[反擊分身劍](07_effects.md#75-精準迴避反擊的分身劍) · [精準迴避殘像](07_effects.md#78-精準迴避殘像)
- **實作**：[反擊流程](../../../Source/Object/Character/Lucian/Action/LucianAction_JustEvadeAttack.cpp) · [範圍判定與命中](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)

## 1.11 鎖定的取得、維持與解除

按鎖定鍵選一個敵人，再按一次或按鏡頭復位解除。目標超出保持距離就解鎖；目標死亡或被移除則自動補選下一個。瞄準點取敵人的 Hurt 碰撞體中心，不是腳底。

- **使用技巧**：只保存目標的物件 ID，每幀向 `ObjectManager` 重新查詢（不持有指標，敵人被刪也安全）；取得距離與保持距離不同，形成遲滯區間，避免在邊界反覆鎖定／解鎖。
- **設定**：`lockOn.acquireDistance`、`lockOn.releaseDistance`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：候選不做遮蔽物檢查。畫面內的敵人優先；畫面內沒有候選時，才從鏡頭前方挑選。Rail 模式不能鎖定。
- **實作**：[LucianLockOn.cpp](../../../Source/Object/Character/Lucian/LucianLockOn.cpp)

## 1.12 選敵與左右換敵

初次鎖定優先選畫面內、最靠近畫面中央的敵人（橫向依畫面比例修正），距離相同時選離鏡頭較近的；畫面內沒有敵人時，改選鏡頭前方方向最接近的。鎖定中用 J／L 或右搖桿依畫面方向換敵：從目前目標在畫面上的位置，往輸入方向找最近的敵人；該方向沒有敵人就不換，不會循環。

- **使用技巧**：初次鎖定用投影後的畫面座標比較離中央的距離，畫面外的候選才用「鏡頭前向 · 朝敵人方向」的內積；換敵以「畫面距離 ×（1 + 角度偏差 × 2）」為分數，方向在 45° 內的優先，找不到時放寬到 100°；右搖桿換敵做邊緣偵測（跨過門檻才觸發一次，推住不連切）；搖桿放開時的回彈由輸入層的防回彈濾波擋掉（見 10.7 輸入），不會誤觸反向換敵。
- **設定**：`lockOn.switchStickDeadZone`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：左右換敵只接在 Free3D 模式。
- **實作**：[LucianLockOn.cpp](../../../Source/Object/Character/Lucian/LucianLockOn.cpp)、[InputActions.cpp](../../../Source/Input/InputActions.cpp)
