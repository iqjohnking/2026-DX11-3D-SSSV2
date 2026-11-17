# 第九章 粒子、劍光與視覺演出

本章涵蓋 F156 至 F174。ParticleEffectPresets 讀取可重用的資料，ParticleEmitter 管理一組層，ParticleManager 持有粒子並更新和繪製。角色、敵人與子彈只決定何時、在哪裡要求效果；命中與傷害仍由戰鬥系統處理。

劍的 Ribbon 與反擊分身是另一條幾何表現流程，使用真實劍端點或分身姿勢產生帶面，沒有把整條軌跡直接當成攻擊體。粒子與劍光都參與 HDR 世界繪製，後處理與 Bloom 見第八章，事件時序見第七章。

實作狀態區分已使用的預設與僅具備的共用選項。半球發射、多張貼圖切換已有程式能力，現有資料未見完整使用例。所有敘述為固定版本靜態核對。

### F156 多層粒子組成命名特效

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleEffectPresets 讀取 particles.json 的 layerDefaults、layers 與 effects，先驗證所有粒子層，再依效果名稱收集各層。ParticleEmitter 為每層建立獨立發射元，讓一次命名效果可同時包含火焰、煙、火花或碎片；任何一層建立失敗時，整個替換不會半套用。

**設定、關聯與限制**　目前 RobotExplosion 組合五層，RobotElectricDischarge 組合三層，角色與子彈以效果名稱要求播放。素材路徑、atlas 與生成參數在粒子資料檔，開始和停止時機交給使用端。某個未使用層格式錯誤也會阻止該資料檔讀取，方便早期發現壞設定。

[主要實作 ParticleEffectPresets.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleEffectPresets.cpp#L191)

### F157 單次爆發與持續發射

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Emit 依每層 burstCount 一次生成，Play 先在指定位置爆發，效果標為 loop 時再啟用持續發射。ParticleManager 每幀累加各發射元時間，跨過 spawnInterval 就依 spawnCount 範圍生成粒子，適合電弧、蓄力火焰等持續效果，也可純手動發射。

**設定、關聯與限制**　設定在 particles.json 的 effects.loop、各層 burstCount、spawnInterval 與 spawnCount。循環效果至少需要一個能持續生成的層。單幀補發有 64 次上限，避免長時間停頓後一次補出過量粒子；實際上限另受各層 maxParticles 限制。

[主要實作 ParticleEmitter.cpp 第 50 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleEmitter.cpp#L50)

### F158 停止發射後保留既有粒子

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　停止或銷毀 ParticleEmitter 時只取消發射元的登錄與持續發射，ParticleManager 繼續持有已生成粒子所需的設定及貼圖。每幀照常更新粒子直到壽命結束，當該發射元已取消且存活數歸零才回收資料，使敵人本體移除後爆炸與煙霧仍能播完。

**設定、關聯與限制**　一般停止使用 SetEmissionEnabled 或 UnregisterEmitter，若要立刻清空才走 ClearParticles 或世界清理。這種生命週期與動作的循環效果中斷相連，但所有權分開。切換關卡時 Game 清除粒子世界，不能依賴它們跨場景自然播完。

[主要實作 ParticleManager.cpp 第 131 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L131)

### F159 Billboard 與 Cross 交叉平面粒子

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　一般粒子把位置與旋轉交給 SpriteBillboard，繪製時面向目前攝影機。Cross 模式改用給定座標框架，畫一片平面及繞 X 軸九十度的第二片，讓附在電極附近的電弧從不同方向都較容易看見，且可跟隨骨骼附件方向。

**設定、關聯與限制**　particles.json 的 facing 選 billboard 或 cross，近戰機器人的 RobotElectricArc 與 RobotElectricCharge 已使用 cross。兩個平面沒有立體體積與光照求解；深度採只讀、雙面繪製。Cross 的尺寸、角度和附件框架仍由粒子及發射元設定決定。

[主要實作 ParticleManager.cpp 第 339 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L339)

### F160 各軸、球形與半球形初速度

**實作狀態**　共用能力，AxisRange 與 Sphere 已由現有特效使用。

**用途、觸發與流程**　GenerateVelocity 在 AxisRange 模式分別取 XYZ 的最小與最大範圍。Sphere 在單位球內取隨機向量、正規化後乘隨機速度，Hemisphere 另外將 Y 變成正值，提供向上半球擴散。這些值在粒子出生時決定，之後交給重力更新。

**設定、關聯與限制**　設定為 velocityDistribution、velocityMin、velocityMax 及 speed。盤點修正，半球模式程式已具備，這份快照的現有粒子預設未見 Hemisphere 使用例；它屬可配置的共用能力。設定沒有任意錐形方向、風場或根據碰撞反射的發射模型。

[主要實作 ParticleManager.cpp 第 386 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L386)

### F161 粒子出生範圍與延遲

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　SpawnParticle 在發射元位置周圍隨機選水平角度、半徑與高度，再保存出生延遲。ParticleManager 更新時先消耗 delay，剩餘時間才加入粒子年齡與移動；尚未到時間的粒子不繪製，因此可用多層延遲形成爆炸後續火焰或殘留電弧。

**設定、關聯與限制**　設定在各粒子層 spawnRadius、spawnHeight 與 spawnDelay，支援固定值或範圍。半徑採直接均勻取值，沒有面積均勻分布保證。延遲粒子已占用該層存活容量；移動中的一般世界發射元更新位置只影響後續生成，已發射粒子不會全部被拉回新位置。

[主要實作 ParticleManager.cpp 第 413 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L413)

### F162 粒子的隨機生命與外觀參數

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每個粒子出生時，獨立抽取壽命、起始及結束大小、初始旋轉角與角速度，再把它們存在粒子本身。相同效果中的碎片和火花因此有不同節奏，後續更新不會每幀重抽，能保持一顆粒子的外觀連續性。超過壽命就回收並更新發射元存活數。

**設定、關聯與限制**　資料位於 particles.json 的 lifeTime、startScale、endScale、rotation、rotationSpeed 等欄位。顏色目前由各層固定起終值提供，沒有隨機色漸層。粒子數受 maxParticles 限制，隨機來源沒有對外提供本次效果種子，無法據此宣稱每次重播完全一致。

[主要實作 ParticleManager.cpp 第 413 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L413)

### F163 粒子重力與速度更新

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleManager 在消耗出生延遲後，以本次剩餘秒數增加年齡，將 gravity 乘時間自 Y 速度扣除，再以速度積分位置，並累加旋轉。正重力向下，負重力可讓煙往上飄，所有效果共用這條更新流程。慢動作或世界暫停時，使用 Game 傳入的遊戲時間。

**設定、關聯與限制**　重力在 particles.json 各層 gravity 調整，初速度見 F160。此處使用單步速度及位置積分，沒有粒子與地面、角色的碰撞，亦無固定物理細分。想改火花彈跳或煙受風影響，需要額外行為；單純增加設定欄位不會自動具備這些效果。

[主要實作 ParticleManager.cpp 第 222 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L222)

### F164 粒子顏色、尺寸與淡入淡出

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　繪製時用年齡除以壽命取得進度，線性插值大小與 RGB。Alpha 另外由 fadeOutStart 決定何時從起始值變到結束值，fadeInEnd 可在開頭再乘上漸入比例。RGB 轉為線性空間後交給粒子 Shader，讓煙霧逐漸出現、擴散並消失。

**設定、關聯與限制**　設定為 startColor、endColor、startScale、endScale、fadeInEnd 與 fadeOutStart，尺寸可保留 atlas 圖格長寬比。這是一段式起終插值，沒有任意曲線或多個顏色控制點。透明度與 RGB 的時間處理分開，調整淡出起點不會同步改變尺寸進度。

[主要實作 ParticleManager.cpp 第 312 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L312)

### F165 Sprite Atlas 動畫與隨機圖格

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleManager 依 atlasColumns、atlasRows 算圖格 UV，加入 atlasFrameStart 後選擇相對影格。動畫可按生命進度推進，或出生時隨機選一格並保持，用來共用爆炸圖集、電弧與碎片素材。繪製時還套用圖格 padding，減少取樣到相鄰圖片。

**設定、關聯與限制**　設定位於 particles.json 的 frameCount、randomAtlasFrame、frameOffset 等欄位。多張圖片順序能力另見 F166。圖集只是規則列欄切割，沒有任意矩形打包資料，也沒有骨骼動畫。frameCount 與起點會受圖集總格數限制，錯誤素材格式由讀取器驗證。

[主要實作 ParticleManager.cpp 第 290 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L290)

### F166 貼圖序列與循環影格播放

**實作狀態**　共用能力，多圖格及循環影格已接入。

**用途、觸發與流程**　當 textureSequence 開啟時，Draw 可按壽命進度從 textures 清單選擇圖片，並以相同序列模式計算圖格。若 animationLoopSeconds 大於零，atlas 的影格進度改用年齡取餘數，使一顆長壽粒子可重複播放短動畫，例如玩家死亡光圈。

**設定、關聯與限制**　盤點修正，現有各層 textures 清單都是一張圖片，跨多張貼圖順序切換屬程式具備但目前預設未使用的能力；死亡光圈已有 0.25 秒圖格循環。animationLoopSeconds 影響 atlas 圖格，貼圖清單的選圖仍依整體壽命，兩者不應混為同一個循環時鐘。

[主要實作 ParticleManager.cpp 第 289 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L289)

### F167 粒子透明與加算混合

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每顆粒子繪製前依 IsAdditive 選 Alpha 或加算混合，並共用只讀深度狀態。煙霧可用一般透明覆蓋，火焰與電弧可加亮既有畫面；繪製後恢復原本的混色、深度、剔除與取樣器，避免影響後面的 UI 或模型。粒子目前在 HDR 世界內繪製。

**設定、關聯與限制**　參數位於 particles.json 的 additive，亮度經後處理可進入 Bloom。限制是 ParticleManager 依粒子容器順序逐顆畫，沒有透明粒子的背到前排序；重疊的 Alpha 粒子可能出現順序差異。這一點與 BulletManager 對半透明子彈的排序能力分開。

[主要實作 ParticleManager.cpp 第 287 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L287)

### F168 粒子掛接到物件或骨骼框架

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ParticleEmitter 的 SetAttachmentTransform 會把局部到世界行列傳給每個層。繪製時，粒子保存的局部位置組成框架，再乘附件行列；近戰敵人的電極電弧會以骨骼算出的框架更新，讓效果跟隨電極位置與方向。一般未掛接粒子則直接使用世界位置。

**設定、關聯與限制**　此 API 由使用者持有及更新行列，沒有以骨骼名稱自動尋找附件的通用系統。粒子物理仍在其保存座標積分，因此附著模式下的速度及重力也在局部框架解讀。角色動作事件另一種做法是每幀更新發射位置，已發射粒子的跟隨行為會不同。

[主要實作 ParticleManager.cpp 第 336 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleManager.cpp#L336)

### F169 劍身兩點形成 Ribbon 軌跡

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　劍掛接完成後，UpdateTrail 在攻擊判定窗有效時，取得劍身起點與切先的世界位置並提交 AddSample。連續時間樣本各形成一對頂點，再以 Triangle Strip 連成帶狀表面，留下揮刀經過的位置。單幀跨過完整判定窗時也保留當幀樣本，不必等待下一幀仍開啟。

**設定、關聯與限制**　軌跡顯示採獨立物件，從實際劍姿勢取樣；設定在 sword_trails.json。至少兩個樣本才有可見帶面。它記錄繪製幾何，不用整條帶面做傷害判定，近戰命中仍由劍膠囊及動作窗口處理；暫停或 deltaTime 零時不新增樣本。

[主要實作 LucianSword.cpp 第 133 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSword.cpp#L133)

### F170 依攻擊強度切換劍軌跡樣式

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　AddSample 依 HitStrength 尋找 Light、Medium 或 Heavy 對應的樣式，讓不同攻擊使用不同貼圖、混合、顏色、強度與壽命。樣式改變時不會把新樣本硬接到舊段，並可用 bladeStartRatio 決定帶面從刀身哪個位置開始，保留切先到指定刀根的範圍。

**設定、關聯與限制**　資料位於 assets/settings/sword_trails.json，由 LucianSwordTrailLoader 載入。傷害與軌跡共用攻擊強度分類，但軌跡強度不會再反向改變傷害。分身劍目前以 Light 樣式提交；若沒有對應有效樣式就不記錄，並受最大段數及每段點數容量限制。

[主要實作 LucianSwordTrail.cpp 第 140 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSwordTrail.cpp#L140)

### F171 劍軌跡補點、老化與斷線

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每個樣本保存年齡，Update 刪除超過樣式壽命的點；BuildVertices 以 CatmullRom 在樣本間補點，再按年齡插值顏色與 UV。AddSample 檢查同一 stream 前一個切先與新切先距離，超過 breakDistance 時建立新段，避免瞬移後拉出很長的連線。

**設定、關聯與限制**　設定包含 lifetimeSeconds、subdivisions、maxPoints、breakDistance、startColor、endColor 與 intensity，位於 sword_trails.json。補點增加顯示密度，不會補回未曾取樣的正確武器運動。不同 stream 分開連接，本體與多把分身可同時使用同一軌跡物件而不互串。

[主要實作 LucianSwordTrail.cpp 第 176 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSwordTrail.cpp#L176)

### F172 精準迴避反擊的多把分身劍

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　JustEvadeAttack 開始時關閉本體劍軌跡，可隱藏原劍並建立多個 Slash。每把分身有打散後的方位區域、隨機半徑、高度、開始時間與時長，更新時以 SmoothStep 進度及四元數插值生成姿勢，分別提交 stream 軌跡；反擊結束後關閉所有分身。

**設定、關聯與限制**　參數在 lucian.json 的 swordSlashes，包含 count、時間、半徑、高度、弧度與姿勢樣式。盤點修正，分身劍是視覺表現，沒有每把劍各自的命中 Collider；實際傷害由 JustEvadeAreaHit 事件對先前選取的敵人施加，詳見 F044。

[主要實作 LucianSwordSlashes.cpp 第 20 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Equipment/LucianSwordSlashes.cpp#L20)

### F173 電弧、蓄力、命中與爆炸特效

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　命名特效已由實際行為觸發。近戰敵人在電極播放 RobotElectricArc，蓄力及放電改用對應效果；Lucian 重攻擊在 Charge 階段用 Effect 事件開啟 ChargeFire；敵方子彈命中由 BulletManager 發 BulletHit，機器人死亡完成時在身體中心爆出 RobotExplosion。

**設定、關聯與限制**　外觀層配置集中於 particles.json，觸發時機則分散在敵人事件、lucian.json 動作事件及 bullet_styles.json 的 hitEffect。這個索引合併了多個具體預設，完整規格需連同 F156 至 F168 的元件能力閱讀。預設存在不代表可自由選單播放，仍需要對應使用端。

[主要實作 ParticleEffectPresets.cpp 第 191 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Particles/ParticleEffectPresets.cpp#L191)
[近戰敵人放電效果](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotMelee.cpp#L218) [死亡爆炸使用端](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/EnemyRobot/EnemyRobotBase.cpp#L288) [子彈命中特效使用端](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Projectile/BulletManager.cpp#L195)


### F174 玩家死亡光圈、升空與淡出

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　死亡後 Lucian 停用輸入與身體、受傷及攻擊判定，關閉鎖定、射擊和循環事件。死亡動畫以當前姿勢轉場，UpdateDeathPresentation 用平滑進度向上位移、定時發出死亡光圈，尾段逐漸降低模型透明度。演出完成由關卡流程接手 Game Over。

**設定、關聯與限制**　資料位於 lucian.json 的 death 與 actions.Dead，粒子使用 particles.json 的 LucianDeath。死亡演出更新耳朵、裙子及裝備，但不再執行正常移動與重力。演出物件保留到重建關卡；致命傷與視覺結束是不同時點，透明度歸零後不等同一般敵人的延後刪除。

[主要實作 LucianAction_Dead.cpp 第 54 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dead.cpp#L54)

[死亡光圈設定](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/particles.json#L40)

