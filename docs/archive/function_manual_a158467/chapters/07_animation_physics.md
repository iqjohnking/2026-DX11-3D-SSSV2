# 第七章 動畫、IK 與角色晃動

本章涵蓋 F109 至 F130，以固定版本的實際程式與角色呼叫端為依據。骨骼動畫與二次運動共用最終姿勢，但各自有不同責任。

主要順序是動作控制器決定播放與時間，Animator 取樣及混合，角色移動完成後套用 Foot IK，再更新耳朵與裙子，最後同步裝備與繪製。RunTurn180 的素材位移需要在移動前取得，細節見 F120。判定與接續規則見第二章，工具操作見第十六章。

本章有三項歷史差異需保留。現有轉場模式為 Immediate 與 Early Exit；Foot IK 已有骨盆下降；接地取樣點目前採 Foot 下方。README 中較早的說法不作現況依據。所有項目僅完成靜態核對，未聲稱遊戲內效果已驗證。

### F109 骨骼動畫的位置、旋轉及縮放取樣

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　動畫播放到指定時間時，AnimationClip 依節點尋找動畫通道。位置與縮放在相鄰 key 間線性插值，旋轉使用四元數 Slerp 並正規化，最後重組局部行列。缺少整條通道或個別種類的 key 時，保留骨架原始局部姿勢，避免沒有旋轉資料的骨骼被轉回單位姿勢。

**設定、關聯與限制**　輸入資料來自匯入的動畫 clip；時間使用素材 ticks，再由 Animator 換算。這是 Lucian 與敵人動畫的共用取樣層，沒有自動重定向不同骨架，也不會自行判斷應播放哪個動作。

[主要實作 AnimationClip.cpp 第 7 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/AnimationClip.cpp#L7)

### F110 骨架階層行列與蒙皮行列重建

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 每次完成取樣、混合或姿勢修改後，依父節點順序把局部行列乘到父節點全域行列，再組合骨骼 Offset、節點姿勢與 RootInverse，產生供繪製使用的蒙皮行列。同一份最終姿勢也提供裝備掛接與 IK 後續查詢，讓各系統使用一致的骨架結果。

**設定、關聯與限制**　初始化要求父節點排在子節點之前，骨骼節點索引必須有效。設定依匯入 Skeleton 與固定骨骼容量；修改姿勢應走 ModifyLocalPose，讓重建一併執行。這裡處理骨架計算，角色世界位移仍交給角色與移動元件。

[主要實作 Animator.cpp 第 364 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L364)

### F111 GPU 骨骼蒙皮

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　角色繪製前由 SkinningPalette 將 Animator 的最終骨骼行列上傳 DX11 常數緩衝，骨骼頂點 Shader 再依頂點的骨骼索引與權重變形位置和方向。一般繪製、投影與法線偵錯都重用已計算姿勢，不在每個描畫 pass 再推進動畫時間。

**設定、關聯與限制**　骨骼上限由 SkinningConstants 共用定義，快照值為 128；傳入矩陣數量須符合容量。CPU 與 HLSL 採 row_major 佈局。這套能力已接入 Lucian 與敵人，並非 GPU 上模擬動畫，動畫取樣與混合目前仍在 CPU 執行。

[主要實作 SkinningPalette.cpp 第 35 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/SkinningPalette.cpp#L35)
[蒙皮頂點 Shader](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_SkinningVS.hlsl#L4)


### F112 動畫循環播放

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 以 deltaTime、TicksPerSecond 與播放速度累加時間。循環動畫用素材長度取餘數，因此待機、移動或其他指定循環的素材會從結尾接回開頭。事件收集另處理跨週期情況，單幀跨過多輪時仍能走訪相應標記。

**設定、關聯與限制**　是否循環由角色動畫定義決定，Lucian 使用 lucian_animations.json，敵人使用 enemy_robot_animations.json。循環只決定素材時間，不會自動重複觸發攻擊動作；動作接續仍由各角色的控制器管理。零長 clip 與速度零的行為受時間檢查限制。

[主要實作 Animator.cpp 第 12 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L12)

### F113 非循環動畫結束後保持最後姿勢

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　非循環動畫推進到素材結尾時，把時間限制在末尾，之後繼續取樣最後一幀。若動作另外指定 StopClipRatio，則在該比例保持，而混合進度仍可繼續完成。自然播放完成通知只發一次，供敵人死亡或其他行動結束處理使用。

**設定、關聯與限制**　Lucian 的動作控制器決定何時切回待機或下一個階段，所以畫面可能在保持姿勢後很快轉場。設定位於動作 playback 與動畫循環資料。IsPlaybackFinished 另要求非循環、沒有正在混合且到達完整 clip 結尾，與任意停止位置的判定分開。

[主要實作 Animator.cpp 第 266 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L266)

### F114 動畫播放速度及播放範圍控制

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　LucianAnimationController 從目前動作對應的播放表取得 Speed、StartClipRatio 與 StopClipRatio，開始時進入指定位置，更新時將速度和停止位置交給 Animator。不同動作可重用同一素材，卻以不同速率或片段播放，並支援階段切換時延續同一段素材。

**設定、關聯與限制**　調整位置主要是 lucian.json 各動作 phases 的 playback，素材循環性另在 lucian_animations.json。循環動畫與提前停止的組合受載入驗證限制。改變素材播放速度會影響以動畫時間決定的階段長度，但不會替任意動作自動產生 Root Motion。

[主要實作 LucianAnimationController.cpp 第 307 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L307)

### F115 動畫之間的姿勢混合

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　要求新動畫且混合時間大於零時，Animator 保存來源播放資料，讓來源與目標各自取樣，再按混合權重對每個骨骼的位置、縮放與四元數旋轉插值。來源可繼續播放，也可按轉場設定凍結目前姿勢，讓不同動作接續時減少姿勢突變。

**設定、關聯與限制**　角色控制器指定目標素材、開始位置、時間與曲線，Lucian 的配對資料位於 lucian_animation_transitions.json。缺少可混合素材或混合秒數無效時走立即播放。此層處理視覺姿勢，動作可否開始、判定窗及位移仍由 ActionController 決定。

[主要實作 Animator.cpp 第 90 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L90)

### F116 混合被打斷時從目前姿勢重新混合

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　在上一段混合尚未完成時再次 BlendTo，Animator 不回頭使用舊來源 clip，而是保存當下顯示的模型空間姿勢，作為新混合的起點。之後把來源姿勢與新目標的模型空間姿勢混合，再換回局部行列，降低接連取消或受擊轉場時的跳動。

**設定、關聯與限制**　同一機制也供 Preserve Current Pose、已保持的來源及轉身補正後姿勢使用。設定由轉場的 preserveCurrentPose 控制部分情況，正在混合的打斷則自動使用目前姿勢。它不會保留舊動作的攻擊事件，也不替來源動作延長有效判定。

[主要實作 Animator.cpp 第 109 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L109)

### F117 各動畫組合獨立設定轉場

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　LucianAnimationTransitions 以來源狀態與目標狀態的配對查找轉場資料，未登記的組合使用共通設定。角色在動作正式開始或預先顯示下一動畫時查詢相同資料，因此可單獨調整某一組銜接，同時保留其他組合的原有手感。

**設定、關聯與限制**　資料位於 assets/animation_settings/lucian_animation_transitions.json，包含混合時間、起始模式、退出比例、曲線與姿勢保留。每名角色持有執行設定，編輯器儲存不會自動改寫其他已存在角色的副本。這些配對不會新增未實作動作，也不取代動作接續規則。

[主要實作 LucianAnimationTransitions.cpp 第 100 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationTransitions.cpp#L100)

### F118 立即轉場與 Early Exit 提前顯示

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Immediate 在動作層允許正式接手時開始混合。Early Exit 由 ActionController 先提供下一動畫候選，來源播放跨過 ExitClipRatio 後，額外的顯示 Animator 提前混合到候選，而正式動作時計及事件繼續沿用原動作。候選改變時會從目前顯示姿勢混回。

**設定、關聯與限制**　設定在轉場配對的 startMode、exitClipRatio 與 blendSeconds。提前顯示同一目標正式接手時不重播顯示動畫。盤點修正，這份快照只接受 Immediate 與 EarlyExitTime，README 的 After Exit Time 歷史敘述不可當成現有第三模式；提前顯示也不會提前放行操作。

[主要實作 LucianAnimationController.cpp 第 327 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L327)

### F119 Linear 與 SmoothStep 混合曲線

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 先將經過混合秒數除以總秒數，得到零到一的進度。Linear 直接使用該值，SmoothStep 使用 p²乘以三減二p，讓混合開頭與結尾變化較緩，再把結果交給各骨骼插值。這會改變兩個姿勢的權重分配，來源與目標本身的播放速度仍各自前進。

**設定、關聯與限制**　曲線由 lucian_animation_transitions.json 的 curve 指定，F3 轉場編輯器可調整。此處只有兩種已實作曲線，沒有任意曲線編輯器或逐骨骼權重遮罩。混合完成後來源資料會清除，避免已結束的來源繼續影響姿勢。

[主要實作 Animator.cpp 第 255 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L255)

### F120 Root Motion 提取與姿勢補正

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　RunTurn180 播放時，控制器讀取 Hips 的前後位置與 Yaw，計算水平位移及角度差，再由 ConsumeRootMotionDelta 交給角色動作層。模型姿勢同步扣回已被角色採用的位移與旋轉，避免視覺與 Transform 同時移動造成雙倍效果，轉場來源也會做座標補正。

**設定、關聯與限制**　盤點修正，此快照的素材 Root Motion 提取主要接在 RunTurn180；一般攻擊前進採動作資料設定距離與播放區間。Hips 節點是此模型的必要條件。移動仍經地形解算，沒有把所有 FBX 的根節點自動套用為世界移動。

[主要實作 LucianAnimationController.cpp 第 169 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L169)

### F121 動畫事件排序、循環通知與播放識別

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Animator 開始播放時建立新的 PlaybackId，複製並排序事件標記。更新時走訪本幀通過的區間，支援只發一次及每輪發送，並處理跨循環邊界的零點事件。非循環素材自然完成後另外發 Finished，接收端可依播放識別拒絕舊動畫遺留的通知。

**設定、關聯與限制**　敵人行動層已使用這些通知處理 Shoot、ShootEnd 與 DeathRemove。Lucian 的正式戰鬥事件另走 F122 的動作時計，以免先行顯示產生戰鬥效果。動畫來源與開始位置決定走訪範圍，從中間開始不會無條件補發所有早先事件。

[主要實作 Animator.cpp 第 142 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/Animator.cpp#L142)

### F122 動作事件的四種時間基準

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Lucian 動作事件支援整招比例、階段比例、階段秒數與完整素材比例。DispatchActionEvents 把不同基準換算成本幀通過順序，再執行判定開關、命名粒子、音效或精準迴避範圍命中。事件可指定所屬階段，循環素材事件可設定只發一次或逐輪重複。

**設定、關聯與限制**　資料位於 lucian.json 各動作 events，名稱契約包含 HitboxOn、HitboxOff、Sound 與 Effect。事件隸屬正式動作，不由提前顯示或編輯預覽發出遊戲效果。動作及階段序號也用來停止循環效果，取消時會立即關閉攻擊判定。

[主要實作 LucianAction_AnimationEvents.cpp 第 18 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp#L18)

### F123 兩節腿部 Foot IK

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　角色接地且目前顯示動畫允許 IK 時，FootIK 先在腳部下方查詢可用表面，再用大腿與小腿長度求出膝蓋及腳踝目標，旋轉對應子樹，讓腳接近地面。目標距離限制在腿長可達範圍，膝蓋彎曲方向依綁定姿勢基準限制，以降低左右扭轉。

**設定、關聯與限制**　共通設定位於 lucian.json 的 footIK，骨架需要 UpperLeg、LowerLeg、Foot、Toes 的正確親子鏈。只修改局部骨架姿勢，不改角色 Transform 與 Body Collider。環境高度查詢與角色實際接地共用地形資料，但 IK 不負責阻擋角色穿牆。

[主要實作 FootIK.cpp 第 318 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L318)

### F124 足底依地面法線調整角度

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　完成腳踝位置解算後，AlignFootToSurface 用 Toes 的足底上方向與命中的地面法線建立旋轉，再校正足部前方，使鞋底朝向斜坡而盡量維持原有朝向。旋轉只作用在 Foot 子樹，腿部位置解算與足底方向處理依序執行。

**設定、關聯與限制**　旋轉比例由 footIK.rotationWeight 控制，零表示保留動畫角度；足底方向與前向基準由初始化骨架校正。此功能依單一腳部下方表面判定，沒有多點腳掌接觸模型或對鞋子每個頂點進行碰撞。過陡表面與可達距離仍受 IK 條件限制。

[主要實作 FootIK.cpp 第 415 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L415)

### F125 足部旋轉後的接觸位置再補正

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　姿勢求解後，CorrectFootContactAfterRotation 再取得目前的接地判定點，檢查它相對表面的帶符號距離。若有足夠誤差，就換算垂直位移、重新解一次腿部位置並對齊方向；誤差很小或表面接近垂直則略過。此路徑已接入 ApplyLeg，實際修正量受當前姿勢影響。

**設定、關聯與限制**　使用同次查詢得到的表面，不在此重新搜尋其他平台。補正沿世界垂直方向，並受到 positionWeight、腿長及法線垂直分量檢查限制。現有 Foot 下方判定點不直接隨足部旋轉偏移，不能據此宣稱已精確模擬整片鞋底。盤點修正，目前 GetSamplePosition 採 Foot 下方與 FootToSoleHeight，舊文件稱 Toes 單點的描述已與實作不一致。

[主要實作 FootIK.cpp 第 469 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L469)

### F126 腳部伸展不足時降低骨盆

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　FootIK 在處理雙腿之前，檢查各腳目標是否超出保留少量彎曲的腿部可達範圍，算出必要的下降量，選較大的需求並限制到 MaxPelvisDrop。骨盆及其子樹一起向下，之後雙腿再各自解算；下降量以指數補間跟隨目標，減少地面突然變化時跳動。

**設定、關聯與限制**　設定為 footIK.maxPelvisDrop 與 pelvisDropRatePerSecond，設為零可停用下降或改為立即跟隨。空中或動畫停用 IK 時清除下降狀態。只修正骨架外觀，沒有移動角色碰撞體。盤點修正，README 歷史段落的未加入骨盆修正已不適用。

[主要實作 FootIK.cpp 第 225 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/FootIK.cpp#L225)

### F127 各動畫獨立設定 Foot IK

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　ApplyFootIK 每次依目前實際顯示的動畫定義，確認角色接地、IK 初始化完成及 IsFootIKEnabled。允許時才修改姿勢，並把該動畫的搜尋下界及接觸容許量交給 FootIK，使待機、走跑或攻擊可以有不同腳部貼地範圍。停用時也清除前次偵錯資訊與骨盆下降。

**設定、關聯與限制**　資料位於 lucian_animations.json 的 footIKEnabled、footIKSearchDown、footIKContactRange，共通範圍位於 lucian.json。動畫值用來擴大共通搜尋及接觸範圍，不能靠較小值縮窄共通下限。這不等同 IK 權重淡入淡出，各動畫開關本身採條件判定。

[主要實作 LucianAnimationController.cpp 第 272 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp#L272)

### F128 耳朵骨骼彈簧晃動

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Lucian 在動畫、Foot IK 與抓無人機身體傾斜確定後，對左右 Ear1 到 Ear2 骨鏈套用 BoneSpringChain。彈簧以動畫的預期末端為目標，根據目標速度變化產生慣性，再施加恢復力與指數阻尼，把末端偏移換回局部旋轉，因此頭部動作會帶動耳朵延遲擺動。

**設定、關聯與限制**　參數位於 lucian.json 的 earSpring，包含 stiffness、dampingRatePerSecond、inertia、maxDegrees。單次積分時間有上限，超過角度會回到限制位置。耳朵呼叫未傳碰撞膠囊，所以目前沒有耳朵與頭髮、頭部或場景的接觸解算。

[主要實作 LucianCharacter.cpp 第 521 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L521)
[骨鏈彈簧計算](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/BoneSpringChain.cpp#L68)


### F129 裙子骨骼彈簧晃動

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　玩家選擇骨骼彈簧方案時，UpdateSkirt 依最終腿部節點建立左右大腿與小腿四個膠囊，再對八組 Dress 骨鏈套用彈簧。末端偏移受慣性、阻尼與角度限制，進入腿部膠囊時向外推出，並去掉朝膠囊內的速度分量，讓裙骨保留沿腿滑動的擺動。

**設定、關聯與限制**　參數位於 lucian.json 的 skirt.spring 與骨彈簧專用腿半徑、留白，方案由玩家偏好 skirtMotion 選擇。切換方案會重設兩種模擬狀態，避免沿用不相容歷史。它修改骨骼姿勢，與 F130 的頂點布模擬擇一執行，沒有場景碰撞或裙片自碰撞。

[主要實作 LucianCharacter.cpp 第 467 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L467)
[骨鏈碰撞與擺動限制](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/BoneSpringChain.cpp#L90)


### F130 裙子頂點布料模擬

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　布料方案先依蒙皮姿勢得到動畫目標，將同位置且骨權重相同的 UV 接縫共用粒子，按 Dress 權重決定可動程度。固定小步長中積分恢復力、阻尼與重力，反覆修正三角形邊長及腿部膠囊碰撞，再把世界粒子換回模型位置，上傳動態網格並混合更新後面法線。

**設定、關聯與限制**　設定位於 lucian.json 的 skirt 內 followStrength、damping、gravity、edgeStiffness 等欄位，以及腿半徑及留白。位移、速度有上限，大幀延遲或瞬間移動會重設到動畫目標。與骨骼彈簧方案擇一使用；目前只處理腿部碰撞，沒有布料自碰撞、場景碰撞或風場，法線接縫也未另做跨頂點焊接。

[主要實作 SkirtCloth.cpp 第 236 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Animation/SkirtCloth.cpp#L236)

[裙子資料設定](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/lucian.json#L108)

