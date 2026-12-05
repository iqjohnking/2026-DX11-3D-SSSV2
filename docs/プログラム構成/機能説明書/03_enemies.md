# 第 3 章　敵人

近戰與遠距離機器人共用 `EnemyRobotBase`（模型、動畫、體力、受擊、死亡），各自有 AI 控制器與動作控制器。AI 只決定「下一步想做什麼」，動作控制器判斷能不能做並執行。數值在 [enemy_robot.json](../../../assets/settings/enemy_robot.json)、[enemy_robot_ranged.json](../../../assets/settings/enemy_robot_ranged.json)。

## 3.1 追蹤、接近與轉向

敵人追蹤建立時指定的玩家。玩家進入偵測距離就走過去，停在停止距離外；移動與待機時逐漸轉向玩家。

- **使用技巧**：AI 與動作分層（AI Controller → Action Controller）；目標用 `weak_ptr` 持有；每幀速度上限設成「剛好走到停止距離」，避免一幀衝過頭；轉向用 `remainder` 取最短角差，再用每幀最大轉角限制。
- **設定**：`actions.Walk.detectionRange`、`stopDistance`、`maxSpeed`、`turnSpeed`（`enemy_robot.json`、`enemy_robot_ranged.json`）。[第 13 章](13_settings_data.md)
- **限制**：沒有視野錐、沒有多目標搜尋，發現玩家時不檢查遮擋。
- **實作**：[EnemyRobotActionControllerBase.cpp](../../../Source/Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.cpp)、[EnemyRobotBase.cpp](../../../Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp)

## 3.2 近戰敵人的局部繞障

正面被牆擋住時，嘗試往左右斜向走出去，並維持該方向一段時間。長時間沒有前進就停下等待，稍後重試。不會走進沒有落腳處的地方；玩家在下方平台時會走到邊緣落下。

- **使用技巧**：探路用「試走一小段」——把測試位移交給移動元件的地形限制函式，看實際能走多少；落腳檢查用表面高度查詢（`EnvironmentSurfaceQuery::CastDown`，在允許落差內找地面）；繞障是左右候選角度依序測試 + 方向保持計時；卡住偵測是「一段時間內位移不足」。
- **設定**：`meleeAI.probeDistance`、`candidateAngleDegrees`、`directionHoldSeconds`、`stuckSeconds`、`detourTimeoutSeconds`、`retrySeconds`、`maxDropHeight`、`groundProbeHeight`（`enemy_robot.json`）。[第 13 章](13_settings_data.md)
- **限制**：這是局部繞障，沒有 NavMesh 或 A*，繞不過大型複雜地形。
- **實作**：[EnemyRobotMeleeAIController.cpp](../../../Source/Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.cpp)

## 3.3 近戰放電攻擊

先蓄力，地面出現逐漸變濃的預警圈與電弧；蓄力結束後以身體為中心的球形範圍造成傷害，維持一小段時間後進入收招。等待重試期間也會週期性放電威嚇。

- **使用技巧**：球形（Sphere）攻擊碰撞體限時啟用；地面預警圈依蓄力進度改變濃度；每輪放電用一個旗標保證只命中一次；電弧粒子掛在電極骨骼上（見 7.3）。
- **地面預警的繪製**：預警圈由畫面深度還原可見表面的世界座標，投影到地形或建築。Stencil 限定接收面，Scissor 限定畫面處理範圍，使角色與道具不接收投影。 [GroundAttackWarning.cpp](../../../Source/Object/Character/GroundAttackWarning.cpp) · [GroundDecalPass.cpp](../../../Source/Graphics/Passes/GroundDecalPass.cpp) · [GroundDecalPS.hlsl](../../../shader/GroundDecalPS.hlsl)
- **放電前的 HUD 警示與音效**：以蓄力剩餘時間及放電動畫距 `Discharge` 事件的時間算出倒數。倒數進入 `electricAttack.counterWarning.seconds`（`enemy_robot.json`）以內時，HUD 在敵人身體中心顯示十字，該敵人依 `counterWarning.type` 播放一次 `JustEvadeWarning`（閃避警告）或 `JustParryWarning`（彈刀警告，彈刀功能尚未實作）。若多個敵人同時預警，HUD 顯示最先放電的敵人。[放電流程](../../../Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp) · [HUD](10_ui_audio_input.md#101-hud)
- **設定**：`electricAttack.chargeSeconds`、`radius`、`activeSeconds`、`recoverySeconds`、`warningColor`、`meleeAI.threatIntervalSeconds`（`enemy_robot.json`）。[第 13 章](13_settings_data.md)
- **限制**：放電球心在放電當下決定，不跟著敵人移動。威嚇放電不檢查玩家是否在範圍內。
- **實作**：[EnemyRobotMelee.cpp](../../../Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp)、[EnemyRobotMeleeActionController.cpp](../../../Source/Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.cpp)

## 3.4 遠距離敵人的射擊與彈幕

太近就後退、太遠就靠近，距離合適、冷卻結束且已經面向玩家才開火。一次攻擊可以有多波，每波可以是單發或水平扇形多發；可設定每波重新瞄準，或鎖定第一波的方向。

- **使用技巧**：開火時點由動畫事件（Shoot、ShootEnd）驅動；扇形是把總角度平分後逐顆旋轉速度向量；彈幕排列與子彈外觀分成兩份資料（pattern 與 style），可任意搭配；子彈交給 `BulletManager` 集中更新，敵人本體不逐顆持有。
- **設定**：`shooting.attackRange`、`retreatDistance`、`cooldownSeconds`、`aimTolerance`、`patterns`、`styles`（`enemy_robot_ranged.json`、`bullet_patterns.json`、`bullet_styles.json`）。[第 13 章](13_settings_data.md)
- **繪製**：敵方子彈使用 GPU Instancing 與 Impostor 批次繪製，見 [11.5 敵方子彈的批次繪製](11_resources.md#115-敵方子彈的批次繪製)。
- **限制**：開火前不檢查視線，可能對著牆射。子彈水平直線飛行，沒有追蹤或弧線。
- **實作**：[EnemyRobotRanged.cpp](../../../Source/Object/Character/EnemyRobot/EnemyRobotRanged.cpp)、[EnemyRobotRangedAIController.cpp](../../../Source/Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.cpp)

## 3.5 受擊與死亡

被打中會閃色並進入受擊動畫，動畫播完、擊退結束且落地後才恢復行動。死亡時先關閉身體與受傷判定、播放死亡動畫，動畫事件觸發爆炸粒子與音效後才從世界移除。

- **使用技巧**：閃色用每物件的 Flash 色彩覆寫（見 6.5），不複製材質；動畫事件帶播放 ID，只接受「這一次播放」發出的 DamageEnd／DeathRemove，舊動畫殘留的通知會被忽略；爆炸粒子交給 `ParticleManager`，本體刪掉後仍會播完。
- **設定**：`body.hitFlashColor`、`hitFlashSeconds`、`animations`（`enemy_robot.json`、`enemy_robot_ranged.json`、`enemy_robot_animations.json`）。[第 13 章](13_settings_data.md)
- **實作**：[EnemyRobotBase.cpp](../../../Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp)
