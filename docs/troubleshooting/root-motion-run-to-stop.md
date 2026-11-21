# 煞車動作（RunToStop）的 Root Motion

紀錄日期：2026-11-21。相關程式：

- `Source/Object/Character/Lucian/Animation/LucianAnimationController.cpp`（`Update`、`FindHipsAnchor`、`CorrectPose`、`PrepareEarlyTransition`）
- `Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp`（`ApplyMovement` 的 RunToStop 分支、`UpdateLocomotionState` 的進入條件）
- `Source/Object/Character/Lucian/Action/LucianAction_RunTurn.cpp`（`UpdateRootMotionRotationAndVelocity`，與折返跑共用）
- `Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp`（前方衝刺放開方向後接煞車）

折返跑也用同一套 Root Motion，見 [root-motion-run-turn.md](root-motion-run-turn.md)。

## 這個動作在做什麼

跑步（Run／Jog）時放開搖桿，或前方衝刺時放開方向，會先播一段「踩煞車」的動畫（`DX11_Lucian_SF_Run_To_Stop.fbx`），再回到站立。這段動畫本身有往前滑的位移，角色要照著動畫的位移停下來，而不是程式自己減速。

## Root Motion 的基本原理（先看這段）

動畫檔裡，角色往前滑是「腰（Hips 骨頭）往前移」。如果什麼都不做，畫面上會發生兩件事之一：

- 角色的位置（Actor）不動，只有身體往前滑出去，動畫一結束就「吸回」原位。
- 程式又另外讓 Actor 往前移，結果身體在 Actor 上再往前滑一次，走了兩倍遠。

Root Motion 的做法是**把腰的位移從動畫「搬」到 Actor 身上**，每一幀做三件事：

1. **量**（`LucianAnimationController::Update`）：動畫往前播一幀，算出腰這一幀水平移動了多少，存成 `m_RootMotionDelta`。
2. **搬**（`LucianAction_Locomotion.cpp` → `UpdateRootMotionRotationAndVelocity`）：把這段位移換成世界座標的速度，交給移動系統（有碰撞，撞牆會停）。
3. **扣**（`CorrectPose`）：把畫面上腰的水平位置拉回動畫開始時的位置（`m_RootMotionAnchor`）。高度不動，所以蹲低、上下晃還在。

結果是：Actor 照動畫的距離前進，身體停在 Actor 上，不會吸回、也不會走兩倍。

幾個細節：

- **只量正式的動畫**：位移只從正式的 Animator（`m_Animator`）量。提前混合用的顯示 Animator（`m_DisplayAnimator`）只負責畫面，不會推動角色。
- **開始時先取基準**：動畫第一次 `Update` 時，在往前播之前先記下腰的位置當基準（`m_IsRootMotionInitialized`）。如果播完才記，第一幀的位移會被吃掉。
- **換動畫就重來**：每次切換動畫都會 `ResetRootMotion`，基準重新取，不會拿上一個動畫的腰位置來比。
- **用開始時的方向換算**：腰的位移是以「動畫開始那一刻角色面向的方向」為準記錄的，所以換算成世界座標時用 `m_ActionStartYaw`（煞車開始時的方向），不是當下的方向。煞車會在 `UpdateLocomotionState` 開始播的那一刻記下這個方向。
- **不搬旋轉**：煞車動畫的腰有一點扭轉，但只留在姿勢上，不轉 Actor（`Update` 裡只有 RunTurn180 會算 `Yaw`）。

## 什麼時候會進入煞車

`UpdateLocomotionState` 裡，沒有移動輸入時，符合下面任一個就播煞車（程式裡分成三個變數）：

| 變數 | 情況 |
| --- | --- |
| `isReleasedFromRun` | 剛從 Run／Jog 放開。放開過程中搖桿會短暫經過淺推（Walk）的範圍，所以給 0.25 秒寬限（`kRunToStopGraceSeconds`），寬限內從 Walk 也算。 |
| `isDashStopping` | 前方衝刺結束時沒有方向輸入。`UpdateDash` 結束時會設定 `m_IsRunToStopRequested`。 |
| `isStopPlaying` | 煞車正在播，就播到完。中途推搖桿會回到一般的移動，煞車就被取消了。 |

煞車不是 Action，而是一般狀態，所以煞車中按攻擊、衝刺等，會照一般狀態的規則直接開始。

## 前方衝刺 → 煞車（Codex 的修改）

衝刺快結束時，會提前開始把煞車動畫混進來（先行表示）。接哪個動畫由 `SelectDashEarlyTransition` 決定；什麼時候開始，由轉場設定的 `BeforeActionEnd` 模式決定：衝刺剩下的秒數等於 `blendSeconds` 時開始。這段時間有兩個東西同時在動：

- **Actor**：還在衝刺，用衝刺的速度前進。衝刺的收尾速度會降到「煞車動畫一開始的速度」（`GetRunToStopStartSpeed`，初始化時量動畫前 0.1 秒的腰位移算出來），所以接上煞車時速度是連續的。
- **畫面**：顯示 Animator 已經在播煞車動畫。

問題在於：畫面上的煞車動畫，腰也會往前滑。這時正式的動畫還是衝刺，所以 Root Motion 沒有在運作，腰的位移不會被扣掉。結果是身體在 Actor 上往前滑出去，等正式切到煞車、Root Motion 開始扣位移時，又一口氣被拉回來，看起來會往前衝再彈回。

解法是 `m_EarlyStopRootAnchor`：

1. 開始提前混合時（`PrepareEarlyTransition`，條件是衝刺 → 煞車），記下當下畫面上腰的水平位置。
2. `FindHipsAnchor` 發現「顯示 Animator 正在播煞車，而且有這個記錄」時，把腰固定在這個位置。這段期間前進交給衝刺速度，動畫只負責姿勢。
3. 正式切到煞車後，畫面還是繼續用同一個顯示 Animator 和同一個固定位置。`BeginTransition` 在「目標就是正在提前顯示的煞車」時不會丟掉這個記錄。所以切換那一刻腰不會跳。
4. 之後換成別的動畫（例如站立）、取消提前混合、或直接重播時，就丟掉這個記錄（`ClearDisplayAnimator`、`CancelEarlyTransition`、`BeginTransition`）。

## 跑步／慢跑 → 煞車（比照衝刺的交接）

衝刺接煞車看起來順，是因為在混合期間「角色由衝刺自己的平滑減速推著走，腰固定住」，正式交給 Root Motion 時已經是煞車姿勢。

跑步／慢跑放開搖桿沒辦法提前預知，原本是一放開就交給 Root Motion。但混合期間量到的是「跑步姿勢混煞車姿勢」的腰：跑步動畫是原地循環，腰只會晃，位移幾乎是 0，所以速度會先從 9 掉到接近 0 再滑出去，看起來頓一下。

現在比照衝刺：從 Run／Jog（含放開途中經過的 Walk）進入煞車時（`m_IsRunToStopCarrying`），混合期間不使用 Root Motion，改用程式把速度從放開時的速度（`m_RunToStopCarrySpeed`）以 SmoothStep 平滑減到煞車動畫的起始速度（`GetRunToStopStartSpeed`），方向是放開時的移動方向。腰在這段時間本來就被固定在混合開始時的位置（`CorrectPose`）。混合完成後才交給 Root Motion；位移的前一幀位置每幀都有更新，所以從這裡接手不會跳。從衝刺進入的煞車不走這條（衝刺已經自己減速，也已經提前混合過了）。

### 依前腳選左右版本（鏡像版）

放開時步伐在哪一步不固定，所以煞車動畫有左右兩版：`DX11_Lucian_SF_Run_To_Stop_Mirror.fbx` 是原檔的左右鏡像（`lucian_animations.json` 的 `mirrorAnimationFile`）。

- 做法：用 Blender 5.2 背景執行腳本，`.L`／`.R` 骨頭配對後逐格「翻轉貼上姿勢」，Armature 節點的位移／旋轉也沿左右軸翻轉，再匯出 FBX。用 assimp（和遊戲同一套匯入）核對：「讀進再存出」與原檔差 0；鏡像版與「原檔左右翻轉＋左右骨頭對調」差 0，腰的前後位移相同、左右相反。
- 選擇：看「正在往前擺的腳」（下一步要著地的腳），不是「位置在前的腳」。只看位置時，前腳若已經踩地往後蹬，接上同一隻腳在前的煞車就會被往前踢回去。初始化時取原檔起播後 0.05 秒，往前（模型空間 -Z）移動較多的腳就是擺動腳；遊戲中每次 Update 記下表示姿勢的兩腳 Z，進入煞車前 `SelectClipBySwingFoot` 用上一幀到這一幀的差找出擺動腳，選擺動腳相同的那一版。從衝刺進入一律用原檔（`BeginDashForward` 會 `SelectOriginalClip`），因為衝刺每次都在同一個姿勢結束、原檔已經調好。
- 兩版長度、速度相同，所以 `holdClipRatio`、轉場、`GetRunToStopStartSpeed` 共用。

## 遇過的症狀與原因

| 症狀 | 原因 | 修正 |
| --- | --- | --- |
| 煞車播完，角色被吸回前面很遠的地方 | 動畫的位移沒有搬到 Actor 身上，畫面卻已經往前滑 | 加入 Root Motion（量／搬／扣） |
| 煞車結束、混到站立之前，全身突然往前傾 | 混合的起點姿勢重新從動畫取樣，取到還沒扣掉位移的腰 | 從 Root Motion 動畫混出時，凍結已經修正過的姿勢（`IsRootMotionAnimation` → `isSourcePoseFrozen`） |
| 煞車之後角色朝左偏 30～45 度 | 把煞車動畫腰部的扭轉也搬到 Actor 的方向上 | 煞車不搬旋轉，只有折返跑會 |
| 速度已經慢下來，卻又往前踏一步才停 | 動畫後段本來就有第二步 | `RunToStop` 的 `holdClipRatio` 設 0.37，只用到第一步 |
| 有時放開搖桿沒有煞車，直接變站立 | 放開過程中經過淺推（Walk），而且當時只在 Run／Jog 時才判定 | 加入 0.25 秒寬限 |
| 放開搖桿時搖桿彈回，觸發折返跑 | 搖桿回彈的瞬間被當成「反方向推」 | 輸入層加入搖桿回彈過濾（`InputActions::FilterStickSnapback`） |
| 跑步放開後先頓一下（速度掉到接近 0）才滑出去 | 混合期間就用 Root Motion，量到的是原地跑步姿勢混進來的腰 | 混合期間改由程式平滑減速交接（見上一節） |
| 衝刺接煞車時，腰往前衝再彈回 | 提前混合期間，煞車動畫的腰位移沒有被扣掉 | `m_EarlyStopRootAnchor`（見上一節） |

## 設定

| 位置 | 鍵 | 目前值 | 說明 |
| --- | --- | --- | --- |
| `assets/settings/lucian.json` | `actions.RunToStop.phases[Main].playback.holdClipRatio` | 0.37 | 動畫播到這裡就停住，不播後面的第二步。 |
| `assets/settings/lucian_animation_transitions.json` | `DashForward → RunToStop` 的 `startMode`／`blendSeconds` | `BeforeActionEnd`／0.15 | 衝刺結束前 `blendSeconds` 秒開始提前混入煞車，剛好在衝刺結束時混完。`exitClipRatio` 不使用。 |
| `assets/settings/lucian_animation_transitions.json` | `RunToStop → Idle`／`CombatIdle` | — | 煞車接回站立的時機與混合。 |
| `LucianAction_Locomotion.cpp` | `kRunToStopGraceSeconds` | 0.25 | 放開搖桿的寬限時間，目前寫在程式裡。 |

## 怎麼確認

- 跑步時放開搖桿：角色應該順著動畫滑一小段後停下，停的位置就是最後的位置，不會被吸回。
- 前方衝刺時放開方向：從衝刺接煞車的那一刻，腰不應該往前衝或往後彈。
- 停下之後角色的方向，應該和放開前跑的方向一樣。
- 如果又出現「吸回」：先確認 `IsRootMotionAnimation` 有包含 RunToStop，再確認 `ApplyMovement` 的 RunToStop 分支有吃到 `ConsumeRootMotionDelta()`。這個分支要求「沒有移動輸入」而且「目前的動畫是 RunToStop」。

## 已知限制

- 煞車中撞到牆，Actor 會被牆擋住，但動畫照樣播完（腰固定在 Actor 上，不會穿牆）。
- `GetRunToStopStartSpeed` 是在初始化時從動畫量出來的。換了煞車動畫，開遊戲時會自動重新量，不用手動調。
- 2D 區域（SideAxis／Rail）的煞車位移沒有額外的軌道修正，偏離量就是動畫本身的左右晃動。
