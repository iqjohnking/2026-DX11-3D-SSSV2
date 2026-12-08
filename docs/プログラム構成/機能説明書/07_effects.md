# 第 7 章　粒子、劍光與演出

角色、敵人與子彈只決定「何時、在哪裡」播放特效；`ParticleManager` 持有所有發射器（Emitter），每個發射器持有自己發出的粒子，由 Manager 統一更新與繪製。粒子與劍光都畫在 HDR 畫面內，會參與 Bloom。

## 7.1 命名特效與發射方式

一個特效（`ParticleEffect`）由多個發射器組成（例如爆炸 = 火焰 + 煙 + 火花 + 碎片），每個發射器發一種粒子。可以單次爆發，也可以持續發射。停止發射或發射者被刪除後，已經生成的粒子仍會播完。

- **使用技巧**：資料驅動的多發射器特效（一個特效可由多個發射器組成，同一發射器設定可被多個特效共用）；發射器與粒子的生命週期分開，所以敵人刪除後爆炸還在；單幀補發次數有上限，避免卡頓後一次噴出過量粒子。
- **限制**：切換關卡時粒子會被清空。
- **實作**：[ParticleEffectLoader.cpp](../../../Source/Graphics/Particles/ParticleEffectLoader.cpp)、[ParticleEffect.cpp](../../../Source/Graphics/Particles/ParticleEffect.cpp)、[ParticleManager.cpp](../../../Source/Graphics/Particles/ParticleManager.cpp)

## 7.2 粒子的生成與運動

每顆粒子出生時隨機決定位置、延遲、初速度、壽命、大小與旋轉，之後受重力與阻力影響移動，顏色與大小從起始值漸變到結束值，並可淡入淡出。

- **使用技巧**：初速度分布有各軸範圍、球形、半球形；重力為負值可讓煙往上飄；阻力讓噴出的粒子逐漸慢下來；出生延遲可做出「先爆炸、後冒煙」的層次。
- **發射方向**：`ParticleEffect::SetRotation` 會旋轉之後發射的出生範圍與初速度，粒子發射後留在世界上（和 7.3 的骨骼掛接不同，掛接是整群跟著走）。Lucian 的動作事件特效會自動帶入角色朝向。
- **變化曲線**：大小用 scaleCurve、淡出用 alphaCurve，可選 linear、easeIn、easeOut、smoothStep；顏色仍依「年齡 ÷ 壽命」線性插值。startScaleAxes／endScaleAxes 是各軸倍率（板子 x 寬、y 高；模型 xyz）。
- **限制**：粒子沒有物理碰撞；沙漠循環風沙使用關卡風向與地面高度查詢。
- **實作**：[ParticleManager.cpp](../../../Source/Graphics/Particles/ParticleManager.cpp)

## 7.3 粒子的繪製

貼圖粒子可面向鏡頭、沿速度拉長，或使用兩片、三片交叉平面。也可用低模繪製粒子。貼圖支援圖集動畫。火焰、電弧用加算混合，煙用一般透明。粒子可以掛在骨骼上跟著移動。

- **使用技巧**：Billboard（永遠面向鏡頭）；Cross（兩片互相垂直的平面，可繞兩片的交線旋轉）；TriPlane（三片共用中心的 XY、XZ、YZ 平面，可一起旋轉）；Velocity（沿移動方向拉長的板子，用於速度線、火花拖尾，拉伸量與速度成比例）；Mesh（依發射方向擺放低模，也可繞模型 Y 軸旋轉）；Sprite Atlas 動畫（依欄列切格，可依壽命推進、循環播放或隨機固定一格）；UV 捲動（讓未切格的貼圖隨時間流動並重複）；Additive／Alpha Blending，深度只讀不寫；柔邊粒子（離牆面、地面越近越透明，避免切邊）；短暫跟隨（發射後先跟著特效移動，之後留在原地，例如衝刺的氣壓殼先被角色往前推再被穿過；角色的 Effect 事件會在所屬 Action／Phase 結束前持續更新特效位置）；骨骼掛接（把特效的局部座標乘上骨骼算出的矩陣，例如近戰敵人的電極）。
- **繪製方式**：每幀把所有發射器的粒子一起依離鏡頭的距離由遠到近排序再畫，不同發射器、不同特效的半透明粒子也能正確前後重疊。板子在 CPU 算好世界座標的頂點，排序後相鄰且貼圖、混色、貼法、柔和距離相同的粒子合成一次繪製；模型粒子逐顆繪製。著色器是 `ParticleEffectVS`／`ParticleEffectPS`。
- **調整流程（Debug）**：在 F3 的 Scene Contents → Particle effects 選擇效果與發射器。每個發射器可依發射與壽命、形狀與貼圖、運動與旋轉等分組調整。`Play on player` 可試播編輯中的設定，`Preview offset` 可調整試播位置，循環試播可按 `Stop`。被多個特效共用的發射器會標示 `[Shared]`。[儲存與生效時機](13_settings_data.md#136-儲存與重讀)
- **限制**：排序以粒子中心為準，大片粒子互相穿插時仍可能看出順序錯誤；不同貼圖的粒子遠近交錯時會被拆成較多次繪製。
- **實作**：[ParticleManager.cpp](../../../Source/Graphics/Particles/ParticleManager.cpp)

## 7.4 劍光軌跡

揮刀時，`LucianSwordTrail` 記錄刀根和刀尖的世界座標，以 Catmull–Rom 插值補點，再把相鄰點連成三角帶。樣式依命中強度 Light、Medium、Heavy 選用。樣本變舊時會淡出，刀尖移動超過設定距離時會另起一段。劍軌跡只負責畫面，傷害由攻擊判定處理。標題展示場景會停用劍軌跡。

- **傳值**。每段共用的 `DistortionPixels` 和 `BrightnessGain` 由 `TrailRenderer` 在繪製前寫入 pixel shader 的 `TrailRefraction` 常數緩衝區（`b0`）。頂點的第一組 UV 供透明遮罩取樣，第二組 UV 的 X 記錄從軌跡首端到尾端的進度，`Color.a` 記錄隨年齡淡出的透明度。
- **折射**。不透明場景和距離霧畫完後，`Game::DrawWorld()` 在有折射軌跡時複製 HDR 場景色，並綁定唯讀的場景深度。Shader 往畫面右側取色，偏移距離在軌跡中央最大，兩側和首尾平滑降到零。水平取樣的兩個像素會各自比較深度，比劍軌跡近的樣本改用原位置的顏色，再做線性插值。最後以 `1 + BrightnessGain` 提亮，並用貼圖 Alpha 與頂點透明度混合回場景。
- **調整**。在 Debug 的 **F3 → Lucian Editor → Sword Trail** 可分別編輯三種命中強度的最大偏移像素和亮度增幅。修改即時套用，**Save** 寫入設定檔，**Reload** 讀回已儲存值。

實作見 [LucianSwordTrail.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSwordTrail.cpp)、[TrailRenderer.cpp](../../../Source/Graphics/Effects/TrailRenderer.cpp) 與 [SwordTrailRefractionPS.hlsl](../../../shader/SwordTrailRefractionPS.hlsl)。設定存於 [sword_trails.json](../../../assets/settings/sword_trails.json)。

## 7.5 精準迴避反擊的分身劍

反擊時原本的劍隱藏，周圍出現多把分身劍依序揮砍，各自留下劍光。

- **使用技巧**：程序化動畫——每把劍隨機決定方位、半徑、高度、開始時間與時長，姿勢用 SmoothStep 進度加四元數插值算出；每把劍用獨立的 stream 寫入同一個軌跡物件，軌跡彼此不會連在一起。
- **繪製**：`ModelRenderer::DrawCopies()` 與 `DrawCopiesShadow()` 各準備一次共通狀態，再依姿勢逐把繪製；保留每把劍本體與外框的順序，不是 GPU Instancing。
- **限制**：分身劍沒有碰撞體，傷害來自 1.10 的範圍事件。
- **實作**：[LucianSwordSlashes.cpp](../../../Source/Object/Character/Lucian/Equipment/LucianSwordSlashes.cpp)

## 7.6 目前使用中的特效

遊戲中會播放近戰敵人的電弧、蓄力與放電、重攻擊蓄力火焰、敵彈命中、機器人爆炸與玩家死亡光圈。[無人機開火](02_equipment_lockon.md#23-連射與子彈)會播放由 TriPlane 閃光和飛散火花組成的槍口特效。

- **使用技巧**：特效由動作事件（`Effect:名稱`）或程式在特定時點觸發。玩家死亡演出見 1.9。
- **實作**：[LucianAction_Dead.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Dead.cpp)、[EnemyRobotMelee.cpp](../../../Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp)、[BulletManager.cpp](../../../Source/Object/Bullet/BulletManager.cpp)

## 7.7 DesertStage 貼地流沙

關卡天氣可以是風沙、雨、雪或無天氣。出生時套用主角所在區域的天氣。玩家走到另一種天氣的區域時，原有粒子會清除，新天氣從玩家周圍開始；兩區使用同一種天氣時會連續播放。離開所有區域後恢復關卡預設。切出風沙區時，遠景砂塵和低空沙幕也會收起，區域的一般距離霧仍可保留。[F3 設定方式](12_editor_debug.md#124-area-與鏡頭光照-profile)

風沙發射元跟隨玩家，已發射粒子留在世界中，依關卡風向移動。每顆粒子的中心依高度場更新高度，板面保持水平並沿速度方向伸長；Soft Particle 使用場景深度淡化地面交界。貼圖是多列柔邊砂塵圖集，每顆粒子隨機選一列，壽命中依序播放該列，形狀一邊流動一邊變化。

- **限制**：地面追蹤目前使用高度場；長板在沙丘坡面可能被地形遮住。F3 調整地形後的查詢同步仍待確認。
- **實作**：[StageWeatherSystem.cpp](../../../Source/Scene/Stage/StageWeatherSystem.cpp)、[ParticleManager.cpp](../../../Source/Graphics/Particles/ParticleManager.cpp)、[ParticleEffectPS.hlsl](../../../shader/ParticleEffectPS.hlsl)

## 7.8 精準迴避殘像

精準迴避的 `Afterimage` 事件會讓主角的模型殘像向前、後、左、右散開。移動期間跟隨主角的姿勢，飛出後在終點停留。淡出時位置保持不變，姿勢會更新，本體顏色和描邊一起淡出。反擊時揮劍的分身見 [7.5](#75-精準迴避反擊的分身劍)。

- **實作**：[殘像姿勢與繪製](../../../Source/Object/Character/Lucian/Equipment/LucianAfterimages.cpp) · [殘像 Shader](../../../shader/AfterimagePS.hlsl)
