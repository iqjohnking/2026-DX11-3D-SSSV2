# 第 1 章　玩家基本操作與動作

本章對應 F001 至 F025。正常遊玩時，`LucianCharacter::UpdateFrame()` 讀取操作，交 `LucianActionController::HandleInput()` 選擇動作，再由 `Update()` 推進動作時計、移動與通常狀態。實際地形位移交 `CharacterMovementComponent`，顯示交動畫控制器，劍與判定在角色姿勢更新後同步。一般移動與排他動作共用排程，但各動作保有自己的開始、更新及結束流程。

所有說明依固定版本靜態核對，沒有執行遊戲。動作調整值在 [lucian.json](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/settings/lucian.json)，素材及循環定義在 [lucian_animations.json](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/assets/animation_settings/lucian_animations.json)。欄位未在個別動作列出時，會使用同檔 actionDefaults 或 phaseDefaults。戰鬥窗口詳見第 2 章，骨骼混合與 IK 詳見第 7 章，物理詳見第 10 章。

本章有一項盤點修正，F006 原先宣稱的搖桿推量變速未在角色移動端成立。F013 也補正了接跑步的條件，結束時檢查方向與慢走狀態，不要求閃避鍵仍按住。

### F001 一般待機

**實作狀態**　遊戲已接入。

沒有移動輸入、角色已接地且沒有排他動作時，`UpdateLocomotionState()` 依角色模式選擇 Idle。它更新顯示動畫與 ActionState，讓站立成為後續移動、跳躍及攻擊的共用起點。切換通常交給動畫控制器混合，重複要求相同動畫不會每幀從頭重播。

設定位於 `lucian.json.actions.Idle.phases`，素材與循環性在 `lucian_animations.json.animations.Idle`。待機本身沒有固定結束時間，輸入是否能出招仍由 freeTransitions 判斷。角色在空中、死亡、受擊擊退或預覽時，會經其他流程處理，不能只看沒有按鍵就認定正在一般待機。 進入 Idle 不會重設體力、裝備資源或場景物件，只改變角色目前動作與顯示。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L284)。

### F002 戰鬥待機

**實作狀態**　遊戲已接入。

攻擊輸入及出招會將角色設為 Combat 模式。已接地、沒有移動時，通常狀態選擇 CombatIdle，保留持劍戰鬥姿勢。控制器只累計連續播放戰鬥待機的時間，達到 timeoutSeconds 後切回 Normal 並選擇 Idle；移動、空中或落地期間會清除這段累計。

目前 `actions.CombatIdle.timeoutSeconds` 為 3 秒，動畫素材另由動畫定義讀取。這個模式也決定劍的手持或背負，與 F047 相連。它表達主角的持劍狀態，程式沒有在此依敵人是否發現玩家來計算全域交戰狀態，因此不能將它直接等同敵人警戒系統。 只有連續戰鬥待機會觸發自動收劍，移動中持劍不會靠同一倒數自行結束。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L337)。

### F003 慢走

**實作狀態**　遊戲已接入。

有移動方向且 Walk 請求有效時，通常移動選用 Walk 的速度及動畫。ApplyMovement 讀取方向、限制轉向，再將計算出的水平速度交給 CharacterMovementComponent 處理牆面、坡面與接地。Walk 請求同時優先於 Run 意圖，避免慢走時仍沿用跑步。

目前 `actions.Walk` 設定起步速度 1、最高速度 3、加速度 9，動畫播放倍率為 0.6，左右腳步聲由循環事件觸發。數值都可經角色資料檔調整。慢走與慢跑共用動作排程，地形或排他攻擊仍可阻止實際位移；朝向與速度的細節見 F007、F008。 目前鍵盤的慢走要求由 Ctrl 提供，手把左搖桿的小推量不會自動轉成此請求。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L165)。

### F004 慢跑

**實作狀態**　遊戲已接入。

有移動方向、沒有慢走及跑步請求時，通常狀態選用 Jog。它提供一般移動的預設步態，使用相同的方向、轉向及地形解算管線，顯示端則播放 Jog 動畫並依事件產生腳步聲。離地後仍會參照目前步態速度，但另外套用 AirIdle 的上限。

目前 `actions.Jog` 的 startSpeed 與 maxSpeed 都為 6，playbackSpeed 為 1.2。沿用 actionDefaults 的 acceleration 為 0，因此目前設定會直接到達目標速度。系統雖提供加減速欄位，仍應分開看待目前資料的效果。沒有搖桿推量到 Jog 速度的比例映射，相關修正見 F006。 慢跑的聲音時點使用完整素材比例，所以播放倍率也會改變實時間的步聲頻率。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L165)。

### F005 跑步

**實作狀態**　遊戲已接入。

跑步由輸入中的 Run 請求、前閃後保留的跑步意圖，或精準迴避結束後的 Run 接續啟動。控制器在有方向且未慢走時選擇 Run 速度與動畫，並保存最近跑步方向，讓反向輸入能進入 RunTurn180。停止輸入、要求慢走或停用操作會清除跑步意圖。

目前 `actions.Run` 的 startSpeed 與 maxSpeed 都為 9，方向記憶為 0.25 秒，播放倍率為 1.2。它依一般移動管線碰撞，沒有獨立穿透地形的位移。跑步也不等同所有時候都以 9 移動，轉向降速、空中上限、地形阻擋及其他動作均會影響最終結果。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L68)。

### F006 類比移動方向輸入與推量變速的盤點修正

**實作狀態**　原盤點需修正。類比方向輸入已接入，推量變速未實作。

盤點修正。原清單將此項寫成「依類比搖桿輸入量調整移動」。目前可以確認的是類比方向輸入。BuildMoveDirection 會將輸入換到相機或區域座標，ApplyMovement 隨後把水平向量正規化，再乘 Walk、Jog 或 Run 的速度。有效方向的長度沒有繼續乘進移動速度。

因此小推與大推會提供方向與是否超過輸入門檻的差異，但此段程式沒有完成推量比例變速。步態速度仍由 `actions.Walk/Jog/Run` 設定。此項保留原編號供對照，應列為原盤點描述過度，不能把它當作已完成的「類比推量控制行走速度」功能。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L204)。

### F007 起步加速、降速與停止

**實作狀態**　遊戲已接入。

StepLocomotionSpeed 讓目前速度向目標速度靠近。起步先保證至少達到 StartSpeed，再依 Acceleration 逐步上升；目前速度較快時依 Deceleration 降速。放開一般移動輸入後，控制器可沿最後方向逐漸減速，直到停止。排他動作的停止則使用該動作的速度結果。

欄位位於 `actions.Walk/Jog/Run` 的 startSpeed、maxSpeed、acceleration、deceleration。值為 0 的加減速度表示立即抵達目標。目前 Walk 有加速，Jog 與 Run 的起步速度等於最高速度，預設減速度為 0。應將「具備可調加減速機制」與「目前所有步態皆平滑加速」區分。 從較快動作回到慢走時，同一函式也能處理向較低目標速度的下降。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L17)。

### F008 移動朝向與轉彎速度控制

**實作狀態**　遊戲已接入。

一般移動先求輸入方向的水平角，再用 TurnDegreesPerSecond 限制每幀轉向。Free3D 接地時會同時讓移動方向畫出轉彎曲線，依轉角與 MinimumTurnSpeedScale 降低速度；模型朝向則以有限角速度追上移動方向。剛好反向時保留上次轉向符號，避免方向抖動。

相關設定位於各步態的 turnDegreesPerSecond 與 minimumTurnSpeedScale。SideAxis、Rail 使用另一種依剩餘朝向角度計算的速度縮放，以免未轉身便向限制軸反向滑走。這裡處理一般移動，攻擊方向及 RunTurn180 分別由 F029 與 F009 處理。 角色的顯示朝向與實際移動方向因此可能短暫不同，這屬於曲線轉彎流程的一部分。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L206)。

### F009 跑步中的 180 度轉身

**實作狀態**　遊戲已接入。

跑步方向記憶尚有效、有新方向且沒有慢走請求時，CanStartRunTurn 將新方向與先前跑步方向做內積比較。符合 RunTurn180.DirectionDot 並通過接續規則後開始轉身動畫。動畫控制器提取 Root Motion，動作層將位移轉為世界速度、旋轉差加入角色朝向，再交移動元件解算。

`actions.Run.directionMemorySeconds` 與 `actions.RunTurn180.directionDot` 控制觸發範圍，播放方式由 RunTurn180.phases 決定。混合來源另做座標補正，避免角色移動後姿勢跳回。它需要可用的方向記憶與素材，普通慢走轉向不會直接套用此動作。 真正觸發仍由 freeTransitions 的 move 規則安排，有其他已保存動作時不會搶先轉身。

主要實作見 [LucianAction_RunTurn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_RunTurn.cpp#L20)。

### F010 前閃避

**實作狀態**　遊戲已接入。

目前 freeTransitions 以 dashPressed、grounded=true、hasDirection=true 選擇 DashForward。開始時先切換動畫，再建立正式動作、清理前一動作狀態，將當下世界輸入方向保存為 m_DashDirection，並把角色朝向轉到此方向。後續閃避維持開始方向，不持續讀新輸入重新導航。

設定在 `actions.DashForward`，包含 MaxSpeed、加減速時間與 Main 階段長度。位移仍通過地形碰撞，受傷判定及精準迴避感測由 F041、F042 處理。接地與取消窗口取決於 JSON 規則，不能只呼叫開始函式就忽略所有動作限制。 開始動畫失敗會拒絕動作，不會先消耗整段位移後才發現缺少素材。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L31)。

### F011 後閃避

**實作狀態**　遊戲已接入。

目前 freeTransitions 在 dashPressed、已接地且沒有移動方向時選擇 DashBackward。EnterDash 依動作開始時的角色水平角，將角色局部後方換成世界方向，讓角色往身後退開；角色朝向本身保持，模型素材的朝向修正交動畫定義處理。

`actions.DashBackward` 可獨立調整速度、加減速時間與持續時間，目前與前閃同為最高速度 12、總長 0.7 秒。它不取得前閃的跑步接續資格，也不在閃避途中追隨新的方向輸入。受傷免疫、精準迴避及被地形阻擋的行為仍使用共用管線。 本次方向保存後不再跟隨攝影機的旋轉改寫，所以後退軌跡保持一致。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L44)。

### F012 閃避速度曲線

**實作狀態**　遊戲已接入。

GetDashSpeedAt 依閃避經過時間計算速度比例，起段線性推進比例後套 SmoothStep，中段維持最高速，結尾用同曲線減速。UpdateDashVelocity 取當幀有效區間中點評估速度；若此幀跨越動作結束，再依有效時間比例縮小速度，避免最後一幀多走整幀距離。

參數是各 Dash 的 maxSpeed、accelerationSeconds、decelerationSeconds 及 Main.durationSeconds。目前加速 0.08 秒、減速 0.18 秒，總長 0.7 秒。這是時間曲線的近似積分，真正位移仍可能因牆面、地形及時間步細分而縮減。 前閃與後閃各自讀取自己的參數，因此能調成不同的爆發速度與收尾感。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L15)。

### F013 前閃結束後接續跑步

**實作狀態**　遊戲已接入。

前閃開始時保存是否未要求慢走，作為 CanContinueDashAsRun 的資格。閃避時間結束時，如果仍有方向且未要求 Walk，就設定 m_HasRunIntent，保存閃避方向及跑步方向記憶，再結束閃避。一般狀態會據此選擇 Run，讓玩家從短促閃避接到持續移動。

設定主要沿用 DashForward 的時間與 Run 的方向記憶及速度。後閃沒有此資格；開始前要求慢走、結束時無方向或後續停止輸入，均不會保留相同跑步效果。此功能以資格與方向判斷，結束時不要求 Dash 按鍵仍持續按住，與舊 README 的說法有差異。

主要實作見 [LucianAction_Dash.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Dash.cpp#L91)。

### F014 地面跳躍

**實作狀態**　遊戲已接入。

JumpStart 接續被接受後，BeginJumpStart 只設定地面跳躍請求，真正起跳由稍後的移動元件一次套用初速度。移動完成後，UpdateLocomotionState 讀取 HasJumpedThisFrame，選擇 JumpStart 動畫、建立階段時計及事件。這樣可避免同一幀因先處理輸入、後選動畫而重複積分移動。

`actions.JumpStart.jumpVelocity` 目前為 8.5，重力則在 movement 設定。CanStartAction 要求接地，freeTransitions 另允許 0.15 秒緩衝，故接近落地的輸入可等待接地。跳躍不保證穿過上方地形，天花板與空中移動仍受移動元件限制。 目前 Space 或手把 A 提供跳躍輸入，長按緩降則由另一個 PodHold 動作負責。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L34)。

### F015 二段跳

**實作狀態**　遊戲已接入。

空中 JumpPressed 優先嘗試 DoubleJump。CanStartAction 檢查未接地且尚未用過二段跳；BeginDoubleJump 重啟 JumpStart 素材，套用 DoubleJump 的播放設定，保存一次垂直初速請求並消耗次數。下一次移動更新把目前垂直速度替換成指定初速，接地時恢復可用次數。

數值在 `actions.DoubleJump`，目前 jumpVelocity 為 8.5。它重用起跳素材，仍有獨立動作狀態及事件。空中輕攻擊的小跳沒有消耗此計數，相關演出見 F216。擊退、死亡或停用操作會阻止新動作，不能藉由二段跳直接取消所有狀態。 同一次跳躍動畫尚未播完也能重啟二段跳，畫面會從當前姿勢重新混合。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L46)。

### F016 一般空中的水平移動

**實作狀態**　遊戲已接入。

一般跳躍與落下仍進入 ApplyMovement，依目前 Walk、Jog、Run 意圖計算水平方向及速度，但最高速度取該步態與 AirIdle.MaxSpeed 的較小值。速度再交 CharacterMovementComponent，與垂直重力共同解算。這提供一般空中方向控制，並延續角色朝向更新。

上限在 `actions.AirIdle.maxSpeed`，目前為 9；步態本身另有速度及轉向設定。AirAttack、AirHeavyAttack、PodHold、JustEvadeAttack 被分類為專用空中動作，各自分派位移函式，因此不能把一般空中控制規則套到每種空中攻擊。空中輕攻擊保留慣性，重攻擊使用垂直階段曲線。 初次跳躍的當幀也會先採用空中速度上限，避免起跳一瞬間留下地面特例。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L171)。

### F017 空中待機與落下狀態

**實作狀態**　遊戲已接入。

角色不再接地時，通常狀態保留尚未結束的 JumpStart，起跳階段完成後選擇 AirIdle 並記錄 Airborne。若從平台直接走出，也能由接地結果進入此流程。姿勢選擇與物理下降分工，AirIdle 顯示動畫，移動元件繼續施加重力與地形碰撞。

設定在 `actions.AirIdle` 及動畫定義的 AirIdle，重力在 movement。這個狀態沒有固定自然結束時間，主要由接地或其他合法空中動作取代。空中重攻擊、抓無人機等排他空中動作先走專用更新，避免一般落下選擇提前覆蓋它們。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L325)。

### F018 落地動作與後續狀態切換

**實作狀態**　遊戲已接入。

移動元件在本幀由空中轉成接地時，UpdateLocomotionState 選擇 Land。沒有移動輸入時會保持尚未結束的落地階段，完成後回到一般或戰鬥待機；有移動輸入時可選擇對應步態。空中攻擊先執行自己的著地清理，再交還通常狀態處理。

設定在 `actions.Land.phases`，目前播放速度為 1.5，落地聲也由此階段事件定義。它依據實際接地結果，不只用高度或動畫播放時間猜測。空中重攻擊另有自身 Landing 階段及固定戰鬥待機出口，應與普通 Land 分開看待。

主要實作見 [LucianAction_Locomotion.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Locomotion.cpp#L329)。

### F019 地面輕攻擊第一段

**實作狀態**　遊戲已接入。

地面輕攻擊經 freeTransitions 選擇 AttackA。BeginAttackA 切換動畫、建立動作及時計、進入戰鬥模式並準備劍；它固定使用起招時的角色前方，不向當下方向輸入轉身。Main 揮刀完成後進 Recovery 收招，收招末段可由移動取消，其他連段及取消由 JSON 規則判定。

`actions.AttackA` 目前傷害 10、Light 反應，主階段前進 1.2，判定在階段 20% 至 65%。Recovery 最長 0.5 秒，末 0.1 秒允許移動。這些時間分別控制判定、前進與接續，修改其中一個不會自動改其他窗口。 開始攻擊只準備武器，劍的傷害判定仍須等 HitboxOn 事件才會啟用。

主要實作見 [LucianAction_AttackA.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackA.cpp#L6)。

### F020 地面輕攻擊第二段

**實作狀態**　遊戲已接入。

AttackA 的合法 LightAttackPressed 接續選擇 AttackB。開始函式接收保存的方向，交 EnterSwordAttack 設定推進與轉向；Main 結束後進入 AttackBRecovery，結束或移動取消後返回通常狀態。AttackB 的流程獨立保留，與第一段共用前進、轉向及劍判定機制。

目前 `actions.AttackB` 傷害 10，沿用 Medium 受擊強度但將擊退速度改為 12，前進距離為 1。Recovery 最長 0.8 秒，末 0.1 秒可移動取消。接第三段的整招窗口與 0.12 秒緩衝寫在 transitions，長按旋轉派生也另有規則。 若沒有新的方向，第二段會使用角色起招時的前方，仍能正常接續攻擊。

主要實作見 [LucianAction_AttackB.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackB.cpp#L6)。

### F021 地面輕攻擊第三段

**實作狀態**　遊戲已接入。

AttackB 的接續規則可啟動 AttackC。開始時同樣取得接續方向、進入戰鬥並清理前一動作；UpdateAttackC 依階段的有效長度結束，沒有 A、B 那種獨立收刀階段。它仍可在設定的後段以閃避、跳躍或長按旋轉派生離開。

目前 `actions.AttackC` 傷害 20、Heavy 強度、前進距離 2，擊退速度 30 並帶向上速度 5。主階段 durationSeconds 為 1.5，播放速度為 1.2，實際長度受動畫範圍與上限共同決定。第三段長按規則目前要求 0.25 秒，詳見 F027，連續點按本身不符合長按條件。 重擊反應使用命中當時決定的方向，後續角色旋轉不會把已施加的擊退重新帶向別處。

主要實作見 [LucianAction_AttackC.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AttackC.cpp#L6)。

### F022 空中輕攻擊

**實作狀態**　遊戲已接入。

空中 LightAttackPressed 可進入 AirAttack。開始時保存原本朝向並提出一次小跳請求，更新時保留起招前的水平慣性、按設定圈數旋轉，將垂直速度替換為小跳速度。每次小跳後乘 HopDecay，連續空中攻擊的升力因此遞減；接地時會恢復倍率。

目前 `actions.AirAttack` 傷害 5、Light 強度，持續 0.4 秒、轉兩圈、起跳速度 5、衰減 0.5。期間不由新移動輸入改變水平慣性，結束或落地才依輸入校正出口朝向。這個小跳與二段跳分開，沒有消耗二段跳次數。 攻擊期間先旋轉角色再同步裝備，劍的判定與當幀顯示姿勢保持相同來源。

主要實作見 [LucianAction_AirAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AirAttack.cpp#L27)。

### F023 地面重攻擊

**實作狀態**　遊戲已接入。

地面 HeavyAttackPressed 依 freeTransitions 啟動 HeavyAttack，先經 Charge 階段，再進 Main 揮刀。BeginHeavyAttack 設定動作、攻擊方向與事件，UpdateHeavyAttack 依階段結束條件前進。進 Main 後使用共用攻擊前進、轉向及劍身判定，揮刀完成即返回通常狀態。

`actions.HeavyAttack` 目前基礎傷害 10、Heavy 受擊強度，前進距離 1。Charge 使用較慢的動畫速度與 holdClipRatio 停格，Main 從素材 20% 繼續。按鍵放開也必須先播放到指定停格位置，不能假設輕點就完全跳過所有準備動作；蓄力等級另見 F024。 蓄力期間沒有另外啟用近戰判定，主階段才依事件開啟實際傷害窗口。

主要實作見 [LucianAction_HeavyAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_HeavyAttack.cpp#L20)。

### F024 重攻擊蓄力與等級

**實作狀態**　遊戲已接入。

Hold 階段持續讀 HeavyAttackHeld，第一次放開時保存該階段已經過秒數，之後重新按住也不會重啟同次蓄力。離開 Hold 時，EnterPhase 遍歷 chargeLevels，挑選達到 minSeconds 的最高項，後續 GetActiveAttack 便回傳該等級的攻擊資料。

目前 `actions.HeavyAttack.chargeLevels` 有一個 1.5 秒門檻，將傷害改為 20、擊退速度改為 40；0.8 秒與 1.5 秒另有火焰事件。放開後為補完前段動畫而經過的時間不計入蓄力。這是資料驅動的分級結果，沒有無限線性增加傷害的計算。 攻擊強度、擊退與傷害可整組覆寫，等級資料的用途不限於只增加傷害數字。

主要實作見 [LucianActionController.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianActionController.cpp#L1034)。

### F025 空中重攻擊的四階段

**實作狀態**　遊戲已接入。

空中 HeavyAttackPressed 啟動 AirHeavyAttack，依 Rise、Hover、Fall、Landing 推進。Rise 將指定高度按 SmoothStep 分配成垂直速度，Hover 等時間與素材停格條件，Fall 指定下降速度並等接地，Landing 關閉攻擊判定後收尾。接地優先於時間，即使上升中碰到地面也可直接進落地階段。

目前 `actions.AirHeavyAttack` 上升 1、上升時間 0.5 秒、下降速度 20、落地收尾 0.25 秒，傷害 25。位移經碰撞解算，沒有一般地面前進或回軌補正。完成後固定接 CombatIdle，該出口不因移動輸入改成跑步。 Hover 的結束檢查包含素材是否到停格位置，不能把這個欄位名稱理解為按住重攻擊不放。

主要實作見 [LucianAction_AirHeavyAttack.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AirHeavyAttack.cpp#L47)。

