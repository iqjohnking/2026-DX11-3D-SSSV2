# 第 5 章　動畫、IK 與晃動

每幀順序：動作控制器決定播什麼 → `Animator` 取樣與混合 → 角色移動完成後套 Foot IK → 更新耳朵與裙子 → 同步劍與無人機 → 繪製。動畫素材定義在 [lucian_animations.json](../../../assets/settings/lucian_animations.json)，轉場在 [lucian_animation_transitions.json](../../../assets/settings/lucian_animation_transitions.json)。

## 5.1 骨骼動畫與 GPU 蒙皮

動畫取樣與混合在 CPU 做，算出每根骨骼的矩陣後上傳 GPU，由頂點 Shader 依骨骼索引與權重變形頂點。同一個動畫素材可以用不同速度、不同區段重複利用。

- **使用技巧**：**骨骼（Bone）階層動畫**——位置與縮放用線性插值、旋轉用四元數 Slerp；依「父骨骼先於子骨骼」的順序把局部矩陣乘成全域矩陣，再乘 Offset 矩陣得到蒙皮矩陣；GPU Skinning（最多 128 根骨骼的矩陣陣列放在常數緩衝）；陰影、描邊等 pass 重用同一份姿勢，不重算。
- **設定**：`animations`、`defaults`（`lucian_animations.json`）。`actions.*.phases[].playback` 下的 `playbackSpeed`、`startClipRatio`、`holdClipRatio`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：沒有骨架重定向（Retarget），換模型要自己核對骨架。
- **實作**：[AnimationClip.cpp](../../../Source/Graphics/Animation/AnimationClip.cpp)、[Animator.cpp](../../../Source/Graphics/Animation/Animator.cpp)、[SkinningPalette.cpp](../../../Source/Graphics/Animation/SkinningPalette.cpp)、[SU_SkinningVS.hlsl](../../../shader/SU_SkinningVS.hlsl)

## 5.2 動畫混合與轉場

切換動畫時新舊姿勢會混合一段時間。每一組「來源 → 目標」可以單獨設定混合秒數、曲線與起始方式。混合途中再切換，會從畫面上當下的姿勢重新開始混合，不會跳動。Before End 模式可以在來源 Phase 正式結束前先把畫面混向下一個動畫：Phase 剩下的秒數等於 earlySeconds 時開始（earlySeconds 和 blendSeconds 相同時，混合剛好在 Phase 結束時完成）。始點以 Phase 的結束為基準，所以改了停止位置（holdClipRatio）、播放速度或 Duration，始點會自動跟著移動；長度由按壓決定的衝刺也用同一個方式。結束時間不固定（等待輸入、溜め）的 Phase 不會提前混合。F3 的 Transitions 時間軸會畫出來源 Phase 的長度、結束線與開始混的位置。

- **使用技巧**：逐骨骼的姿勢混合（Cross Fade）；混合曲線有 Linear 與 SmoothStep；被打斷時保存「目前顯示的姿勢」當新起點；先行混合只改變畫面上的 Animator，正式動作的時計（Action 時計）與事件不受影響。
- **設定**：`blendSeconds`、`startMode`、`earlySeconds`、`curve`、`preserveCurrentPose`（`lucian_animation_transitions.json`）。[第 13 章](13_settings_data.md)
- **限制**：轉場只影響畫面，不會提前開放連段或取消。沒有逐骨骼遮罩（例如上半身單獨播放）。
- **實作**：[Animator.cpp](../../../Source/Graphics/Animation/Animator.cpp)、[LucianAnimationTransitions.cpp](../../../Source/Object/Character/Lucian/Animation/LucianAnimationTransitions.cpp)、[LucianAnimationController.cpp](../../../Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp)

2026-11-23 動畫單一化後的原試玩清單：AttackA／B 收刀接走路與待機、AttackC、HeavyAttack、衝刺接 Run／RunToStop、RunTurn180、跳躍與落地、移動腳步聲、提前轉場中受擊及勝利演出。當時建置通過，但未試玩；本次整理也未重新驗證。

原方案的 `ResolveNextAction()` 合併未採用，因各動作的專屬先行預覽須維持在各自檔案；擴大提前轉場涵蓋範圍也未作為當次修改的一部分。

## 5.3 Root Motion

跑步轉身（RunTurn180）的位移與轉向，以及煞車（RunToStop）的水平位移取自動畫素材。

- **使用技巧**：Root Motion 提取——依 Action 時計查初始化時取樣的 Hips 曲線，把水平位移交給角色移動；RunTurn180 也使用旋轉變化。位移仍經地形碰撞，並從姿勢扣除，避免與 Transform 重複。
- **限制**：RunTurn180 與 RunToStop 使用；一般攻擊的前進是資料設定的距離（見 1.7）。細節見 [煞車](../../トラブルシューティング/root-motion-run-to-stop.md)與[折返跑](../../トラブルシューティング/root-motion-run-turn.md)。
- **實作**：[LucianAnimationController.cpp](../../../Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp)

## 5.4 動畫事件與動作事件

動畫播到指定時間點會發出事件。敵人用動畫事件觸發射擊與死亡移除；Lucian 的戰鬥事件（判定開關、音效、粒子、範圍傷害）改掛在「動作時計」上，並可選四種時間基準。

- **使用技巧**：事件標記排序後，逐幀走訪「本幀跨過的區間」，循環動畫跨圈也不漏；每次播放有一個 PlaybackId，接收端用它拒絕舊動畫的通知；Lucian 事件掛在動作而非動畫上，所以 Early Exit 的先行顯示不會誤觸發戰鬥效果。
- **設定**：`actions.*.events`（`lucian.json`）。[第 13 章](13_settings_data.md)
- `HitboxOn`、`HitboxOff`、`Sound:名稱`、`Effect:名稱`、`Camera:名稱` 的用途與觸發時機，見[動作事件操作說明](../../開発手順/lucian-action-events.txt)。
- **實作**：[Animator.cpp](../../../Source/Graphics/Animation/Animator.cpp)、[LucianAction_AnimationEvents.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp)

## 5.5 Foot IK 腳部貼地

站在斜坡或階梯上時，腳會貼到實際地面、鞋底順著坡面傾斜；腳搆不到地面時骨盆會下降。每個動畫可以單獨開關 IK。

- **使用技巧**：**Two-Bone IK**（大腿、小腿兩節，用腿長解出膝蓋與腳踝位置，膝蓋彎曲方向以綁定姿勢為基準）；腳底下方做表面高度與法線查詢（和角色移動共用同一份地形資料）；鞋底用地面法線對齊；骨盆下降量以指數補間平滑。
- **設定**：`footIK.positionWeight`、`rotationWeight`、`maxPelvisDrop`、`pelvisDropRatePerSecond`（`lucian.json`）。`footIKEnabled`、`footIKMinContactRange`（`lucian_animations.json`）。[第 13 章](13_settings_data.md)
- **限制**：只改骨架外觀，不動角色的 Transform 與碰撞體。每隻腳只查一個點，不是整片鞋底。
- **實作**：[FootIK.cpp](../../../Source/Graphics/Animation/FootIK.cpp)

## 5.6 耳朵晃動

角色移動或轉頭時，耳朵會延遲擺動再彈回。

- **使用技巧**：**骨骼彈簧（Bone Spring）**——對左右 `Ear1 → Ear2` 骨鏈做彈簧模擬：以動畫原本的骨骼末端位置為目標，依目標的速度變化產生慣性，再加恢復力與指數阻尼，最後把末端偏移換回骨骼的局部旋轉；有最大擺動角度限制。
- **設定**：`earSpring.stiffness`、`dampingRatePerSecond`、`inertia`、`maxDegrees`（`lucian.json`）。[第 13 章](13_settings_data.md)
- **限制**：耳朵沒有碰撞，不會被頭或頭髮擋住。
- **實作**：[BoneSpringChain.cpp](../../../Source/Graphics/Animation/BoneSpringChain.cpp)、[LucianSecondaryMotion.cpp](../../../Source/Object/Character/Lucian/Animation/LucianSecondaryMotion.cpp)

## 5.7 裙擺晃動

裙子有兩套方案，玩家可在設定選單切換（BONE／CLOTH），兩者擇一執行。

**骨骼彈簧方案**：對 8 條 `Dress` 骨鏈做和耳朵相同的彈簧模擬，另外用大腿、小腿的膠囊把裙骨往外推，裙子不會穿進腿裡。

**頂點布料方案**：把裙子的頂點當成粒子，直接模擬布料，再把結果寫回動態頂點緩衝。

- **使用技巧**：
  - 骨骼方案：**骨骼（Bone）彈簧鏈 + 膠囊碰撞**（腿部四個膠囊由當幀骨骼位置建立；進入膠囊時推出，並去掉朝內的速度分量，保留沿腿滑動）。
  - 布料方案：質點彈簧／位置約束（固定小步長積分恢復力、阻尼與重力，反覆修正三角形邊長與腿部膠囊碰撞）；依 `Dress` 骨骼權重決定每個頂點的可動程度；UV 接縫上位置相同的頂點共用同一顆粒子；Dynamic Vertex Buffer 每幀上傳並重算法線。
- **設定**：`skirt.spring`、`skirt.followStrength`、`damping`、`gravity`、`edgeStiffness`（`lucian.json`）。`skirtMotion`（`config/player_preferences.json`）。[第 13 章](13_settings_data.md)
- **限制**：兩方案都只和腿碰撞，沒有自碰撞、場景碰撞或風。標題展示場景固定使用骨骼方案（見 9.2）。
- **實作**：[BoneSpringChain.cpp](../../../Source/Graphics/Animation/BoneSpringChain.cpp)、[SkirtCloth.cpp](../../../Source/Graphics/Animation/SkirtCloth.cpp)、[LucianSecondaryMotion.cpp](../../../Source/Object/Character/Lucian/Animation/LucianSecondaryMotion.cpp)
