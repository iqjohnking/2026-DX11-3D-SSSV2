# 折返跑（RunTurn180）的 Root Motion

紀錄日期：2026-11-21。相關程式：

- `Source/Object/Character/Lucian/Action/LucianAction_RunTurn.cpp`（開始條件、`UpdateRootMotionRotationAndVelocity`、`RebaseRunTurnBlend`）
- `Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp`（`Update` 量位移與旋轉、`CorrectPose` 扣回）
- `Source/Object/Character/Lucian/Action/LucianActionController.cpp`（`Update` 裡記錄移動前的矩陣，呼叫 `RebaseRunTurnBlend`）

煞車動作（RunToStop）也用同一套 Root Motion，基本原理寫在 [root-motion-run-to-stop.md](root-motion-run-to-stop.md) 的「Root Motion 的基本原理」，建議先看那段。

## 這個動作在做什麼

跑步時把搖桿往反方向一推，角色會先踩住、轉身，再往新方向跑。轉身的距離和角度都來自動畫（`DX11_Lucian_SF_RunTurnL180_Anim.fbx`，播放速度 1.5），程式本身不另外決定轉多少、移多少。

## 什麼時候會開始

自由接續規則裡有 `"input": "move", "target": "RunTurn180", "grounded": true`。實際的判斷在 `CanStartRunTurn`：

1. 不是走路（淺推不會觸發）。
2. 還記得剛才跑的方向：跑步時會一直記錄，放開後 `Run.directionMemorySeconds`（0.25 秒）內還有效。所以「放開再立刻反推」也算。
3. 現在推的方向和剛才跑的方向的內積 ≤ `RunTurn180.directionDot`（沿用預設 -0.5，大約是夾角超過 120 度）。
4. 沒有其他先行輸入在排隊（`CanStartAction`）。

## 和煞車不一樣的地方：連旋轉也要搬

煞車只搬水平位移。折返跑還要把**旋轉**也搬到 Actor 身上，否則身體轉了 180 度，Actor 還朝著原本的方向，下一個動作就會往回跑。

每一幀：

1. **量**（`Update`）：腰的水平位移，以及這一幀轉了多少（`m_RootMotionDelta.Yaw`）。只有 RunTurn180 會量旋轉。兩者都依 Action 時計查素材的腰位置表（`RootCurve`），不從混合中的畫面姿勢量，所以從跑步混進來的那段也照素材的位移和轉角走。
2. **搬**（`UpdateRootMotionRotationAndVelocity`）：
   - 旋轉：直接加到 Actor 的方向上。
   - 位移：用**開始時的方向**（`m_ActionStartYaw`，在 `BeginRunTurn` → `ResetForActionStart` 時記下）換算成世界座標的速度。
3. **扣**（`CorrectPose`）：腰的水平位置拉回開始時的位置，同時把累計已經搬給 Actor 的旋轉（`m_RootYaw`）從腰上反轉回去。

### 為什麼位移要用開始時的方向

動畫檔裡腰的位置，是用「動畫第一格時角色面向的方向」為準記錄的，轉身過程中的彎曲路線已經包含在這組座標裡。如果改用「當下 Actor 的方向」來換算，Actor 已經被旋轉加過一次了，位移的方向會再多轉一次，路線就會畫出一個過大的弧。

### 為什麼要從姿勢扣掉旋轉

Actor 轉了，畫在 Actor 上的整個身體也跟著轉。如果動畫裡腰的旋轉還留在姿勢上，身體會轉兩倍（360 度）。所以 `CorrectPose` 用 `m_RootYaw`（從開始到現在已經搬給 Actor 的總旋轉）反轉回去。

## 混合時的「凍結姿勢」要跟著重新放好（RebaseRunTurnBlend）

動畫切換時會做混合：上一個動畫的最後姿勢被凍結起來，再慢慢混到新動畫。這個凍結的姿勢是以 Actor 的座標存的。

折返跑每一幀都在轉動、移動 Actor。如果不處理，凍結的姿勢會被 Actor 帶著一起轉、一起走，混合中的身體就會突然扭一下或滑開。

`LucianActionController::Update` 在折返跑期間會先記下移動前的世界矩陣，移動後呼叫 `RebaseRunTurnBlend`，用「移動前 × 移動後的反矩陣」把凍結姿勢放回原本的世界位置：

- 折返跑在這一幀結束、已經開始混到下一個動畫（例如 Run）時：重新放好 Animator 的凍結姿勢。
- 還在轉身時：只有提前顯示中（Animator 已經在混下一段）才重新放好凍結姿勢。

另外，從折返跑混出去時，混合的起點會用「已經扣過位移和旋轉的姿勢」（`IsRootMotionAnimation` → `isSourcePoseFrozen`），不會重新從動畫取樣出還沒扣過的腰。

## 可能看到的症狀與該看的地方

| 症狀 | 先看哪裡 |
| --- | --- |
| 轉完身後角色朝向不對、往回跑 | Actor 沒拿到旋轉：`Update` 裡只有 `m_AnimationState == RunTurn180` 才算 `Yaw`，確認狀態名稱沒變。 |
| 轉身時身體轉了兩圈或扭成麻花 | `CorrectPose` 沒有扣掉 `m_RootYaw`，或 `ResetRootMotion` 沒在切換動畫時歸零。 |
| 轉身的路線畫出一個過大的弧、落點偏掉 | 位移換算用了當下的方向，而不是 `m_ActionStartYaw`。 |
| 轉身結束、接回跑步的那一下身體閃一下或滑開 | 凍結姿勢沒有重新放好：確認 `RebaseRunTurnBlend` 有被呼叫（`isPreviouslyTurning`）。 |
| 放開搖桿時莫名其妙觸發折返跑 | 搖桿放開後回彈到反方向。輸入層的 `InputActions::FilterStickSnapback` 會把大力推之後 0.035 秒內幾乎反向的輸入當成 0。 |
| 想反推卻沒有觸發 | 推得太淺（走路），或放開超過 0.25 秒才反推（`Run.directionMemorySeconds`），或角度沒超過 `directionDot`。 |

## 設定

| 位置 | 鍵 | 目前值 | 說明 |
| --- | --- | --- | --- |
| `assets/settings/lucian.json` | `actions.RunTurn180.phases[Main].playback.playbackSpeed` | 1.5 | 播放速度。位移和旋轉都照動畫，所以加快也會讓轉身更快完成（總距離不變）。 |
| `assets/settings/lucian.json` | `actions.RunTurn180.directionDot`（沒寫就用 `actionDefaults`） | -0.5 | 反推要多反才觸發。越接近 -1 越要正反方向。 |
| `assets/settings/lucian.json` | `actions.Run.directionMemorySeconds` | 0.25 | 放開搖桿後還記得跑步方向多久。 |
| `Source/Input/InputActions.cpp` | `kSnapbackHighTilt`／`kSnapbackSeconds`／`kSnapbackOppositeDot` | 0.7／0.035／-0.5 | 搖桿回彈過濾。 |

## 已知限制

- 動畫只有「向左轉 180 度」一種，不管往哪邊反推都是向左轉。轉完的方向是「開始方向 + 動畫的轉角」，不一定剛好對準搖桿。之後接上跑步，會用一般的轉向補齊剩下的角度。
- 轉身中撞到牆，位移會被牆擋住，但旋轉照樣進行。
