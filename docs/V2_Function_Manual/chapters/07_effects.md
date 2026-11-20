# 第 7 章　粒子、劍光與演出

對應舊版 F156–F174。角色、敵人與子彈只決定「何時、在哪裡」播放特效；粒子由 `ParticleManager` 統一持有、更新與繪製。粒子與劍光都畫在 HDR 畫面內，會參與 Bloom。特效資料在 [particles.json](../../../assets/settings/particles.json)，劍光在 [sword_trails.json](../../../assets/settings/sword_trails.json)。

## 7.1 命名特效與發射方式（原 F156–F158）

一個特效名稱對應多個粒子層（例如爆炸 = 火焰 + 煙 + 火花 + 碎片）。可以單次爆發，也可以持續發射。停止發射或發射者被刪除後，已經生成的粒子仍會播完。

- **使用技巧**：資料驅動的多層特效（layers 組成 effects）；Emitter 與粒子的生命週期分開，所以敵人刪除後爆炸還在；單幀補發次數有上限（64 次），避免卡頓後一次噴出過量粒子。
- **設定**：`particles.json` 的 layerDefaults、layers、effects（loop、burstCount、spawnInterval、spawnCount、maxParticles）。
- **限制**：切換關卡時粒子會被清空。
- **實作**：[ParticleEffectPresets.cpp](../../../Source/Graphics/Particles/ParticleEffectPresets.cpp)、[ParticleEmitter.cpp](../../../Source/Graphics/Particles/ParticleEmitter.cpp)、[ParticleManager.cpp](../../../Source/Graphics/Particles/ParticleManager.cpp)

## 7.2 粒子的生成與運動（原 F160–F164）

每顆粒子出生時隨機決定位置、延遲、初速度、壽命、大小與旋轉，之後受重力影響移動，顏色與大小從起始值漸變到結束值，並可淡入淡出。

- **使用技巧**：初速度分布有各軸範圍、球形、半球形；重力為負值可讓煙往上飄；顏色與大小依「年齡 ÷ 壽命」線性插值；出生延遲可做出「先爆炸、後冒煙」的層次。
- **設定**：各層的 velocityDistribution、speed、spawnRadius、spawnHeight、spawnDelay、lifeTime、gravity、startColor／endColor、startScale／endScale、fadeInEnd、fadeOutStart。
- **限制**：粒子沒有碰撞、沒有風，也沒有曲線編輯（只有起點到終點的線性變化）。
- **實作**：[ParticleManager.cpp](../../../Source/Graphics/Particles/ParticleManager.cpp)

## 7.3 粒子的繪製（原 F159、F165–F168）

粒子是貼圖平面，可以面向鏡頭，也可以用兩片交叉平面。貼圖支援圖集動畫。火焰、電弧用加算混合，煙用一般透明。粒子可以掛在骨骼上跟著移動。

- **使用技巧**：Billboard（永遠面向鏡頭）；Cross（兩片互相垂直的平面，用在電弧，從各角度都看得到）；Sprite Atlas 動畫（依欄列切格，可依壽命推進、循環播放或隨機固定一格）；Additive／Alpha Blending，深度只讀不寫；骨骼掛接（把 Emitter 的局部座標乘上骨骼算出的矩陣，例如近戰敵人的電極）。
- **設定**：各層的 facing、atlasColumns、atlasRows、frameCount、randomAtlasFrame、animationLoopSeconds、additive。
- **限制**：透明粒子沒有由遠到近排序，重疊時可能有順序錯誤。
- **實作**：[ParticleManager.cpp](../../../Source/Graphics/Particles/ParticleManager.cpp)

## 7.4 劍光軌跡（原 F169–F171）

揮刀時刀身掃過的地方留下一條帶狀光軌，依輕、中、重攻擊使用不同樣式，隨時間淡出。

- **使用技巧**：Ribbon Trail——每幀取刀身根部與刀尖兩個世界座標當樣本，連續樣本以 Triangle Strip 連成帶面；樣本之間用 **Catmull-Rom 樣條**補點讓弧線平滑；每個樣本記錄年齡，顏色與 UV 依年齡變化；刀尖瞬移超過 breakDistance 就斷開成新的一段，避免拉出長線。
- **分工**：`LucianSwordTrail` 記錄樣本、計算 CPU 頂點與樣式範圍；`TrailRenderer` 持有動態 buffer，負責上傳、狀態設定與繪製送出。
- **設定**：`sword_trails.json` 各強度的 lifetimeSeconds、subdivisions、maxPoints、breakDistance、bladeStartRatio、startColor、endColor、intensity。
- **限制**：劍光只是畫面效果，不參與傷害判定。軌跡物件停用時不記錄樣本（標題展示場景會停用它）。
- **實作**：[LucianSwordTrail.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSwordTrail.cpp)、[TrailRenderer.cpp](../../../Source/Graphics/Effects/TrailRenderer.cpp)、[LucianSword.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSword.cpp)

## 7.5 精準迴避反擊的分身劍（原 F172）

反擊時原本的劍隱藏，周圍出現多把分身劍依序揮砍，各自留下劍光。

- **使用技巧**：程序化動畫——每把劍隨機決定方位、半徑、高度、開始時間與時長，姿勢用 SmoothStep 進度加四元數插值算出；每把劍用獨立的 stream 寫入同一個軌跡物件，軌跡彼此不會連在一起。
- **繪製**：`ModelRenderer::DrawCopies()` 與 `DrawCopiesShadow()` 各準備一次共通狀態，再依姿勢逐把繪製；保留每把劍本體與外框的順序，不是 GPU Instancing。
- **設定**：`lucian.json` 的 `swordSlashes`（count、時間、半徑、高度、弧度）。
- **限制**：分身劍沒有碰撞體，傷害來自 1.10 的範圍事件。
- **實作**：[LucianSwordSlashes.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSwordSlashes.cpp)

## 7.6 目前使用中的特效與玩家死亡演出（原 F173–F174）

已接上遊戲的特效：近戰敵人的電弧、蓄力與放電；重攻擊蓄力火焰；敵彈命中；機器人爆炸；玩家死亡光圈。

玩家死亡時關閉輸入與所有判定，播放死亡動畫，身體緩緩上升、定時發出光圈，最後淡出，結束後交給關卡流程進入 Game Over。

- **使用技巧**：特效由動作事件（`Effect:名稱`）或程式在特定時點觸發；死亡淡出走 Alpha Dither（見 6.3）。
- **設定**：`lucian.json` 的 `death`、`actions.Dead`；`particles.json` 的 LucianDeath、RobotExplosion、RobotElectricArc 等。
- **實作**：[LucianAction_Dead.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Dead.cpp)、[EnemyRobotMelee.cpp](../../../Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp)、[BulletManager.cpp](../../../Source/Object/Projectile/BulletManager.cpp)
