# 第 4 章　鎖定目標

本章對應F057至F065，共9個原盤點索引，程式碼快照為 `a158467b4fc2ca50f66253de83daeb976f22a2fc`。以下以靜態程式核對為準，未執行遊戲驗證。

## 系統概觀

LucianLockOn由LucianCharacter持有，觀察角色與ObjectManager，僅保存目標ID。它負責候選、取得、維持、換敵與失效處理；相機、無人機和HUD都各自查詢這份結果。

主要流程為輸入切換或換敵 → 篩選角色與距離 → 依Camera前方方向排序 → 保存ID → 每幀重新確認有效性。新目標用取得距離，現有目標用較大的保持距離。

**跨章關聯** 第3章以鎖定點瞄準子機，第6章根據目標構圖，第12章顯示候選與鎖定框。陣營、存活及Hurt形狀由角色和碰撞章提供。

**盤點修正** 原F060的較近應精確理解為攝影機至目標瞄準點距離。候選檢查沒有遮蔽物測試、完整畫面內判斷或獨立IsActive條件。左右換敵的常規輸入僅接於Free3D；SideAxis及TopDown2D可鎖定，但不能由此推定它們也有同樣換敵操作。

## 功能說明

### F057 鎖定與解除鎖定

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家可操作且存活時，LockOn按下會進入TryToggleLockOn。LucianLockOn.Toggle已有TargetId便清除，否則呼叫SelectTarget挑選候選；找到目標才回報操作成功，空集合時維持未鎖定。

**流程與設定** LucianLockOn只保存目標物件ID，查詢時再向ObjectManager尋找，不長期持有敵人的生命週期。CameraReset也會直接清除鎖定，死亡時同樣清除；角色UpdateLockOn則每幀檢查原目標有效性。

**關聯與限制** acquireDistance等參數位於lucian.json.lockOn。鎖定資料供相機、子機與HUD共同使用，但只有Free3D加適當Orbit相機才採3D鎖定運鏡；SideAxis與TopDown2D仍可保留瞄準，Rail不接受候選。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L55)、[Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L712)。

### F058 候選敵人的條件篩選

**實作狀態** 遊戲已接入。

**用途與觸發** 初次鎖定、查詢候選框、換目標及原目標維護都共用IsCandidate。玩家與目標必須存活、雙方是敵對陣營，且玩家移動模式須為Free3D、SideAxis或TopDown2D。

**流程與設定** 距離以玩家與敵人的Transform位置計算。新候選使用AcquireDistance，原鎖定目標可保留至ReleaseDistance，因此兩個距離形成取得與保持的緩衝區；快照分別為20及25。參數位於lucian.json.lockOn。

**關聯與限制** SelectTarget後續另要求目標位於攝影機前半空間。這裡未以關卡遮蔽物或完整視錐判斷可見性，也沒有獨立的IsActive檢查，因此不能把候選條件描述成所有畫面可見且啟用的敵人。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L78)。

### F059 以畫面中央方向優先選敵

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家初次鎖定或查詢未鎖定候選時，SelectTarget使用switchDirection等於零的選法，優先選擇最接近鏡頭注視方向的敵人，讓鎖定結果貼近玩家正在看的位置。

**流程與設定** 程式從Camera位置朝敵人瞄準點建立單位方向，與Camera前向做內積作CenterScore。分數不大於零的候選先排除，剩餘取最大分數。這個幾何排序沒有額外權重設定，距離上限仍由lockOn設定提供。

**關聯與限制** 分數描述視線夾角，沒有投影成畫面像素後計算中心距離，也未要求落在FOV範圍，因此前半空間但畫面外的敵人仍可能被選到。HUD是否畫出候選框由投影顯示流程決定。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L108)。

### F060 同方向候選的距離優先

**實作狀態** 遊戲已接入，需補正原盤點的距離基準。

**用途與觸發** 在F059的候選中央分數完全相同時，程式使用距離作第二排序，優先選較靠近攝影機的瞄準點，使同方向重疊敵人的取得有明確結果。

**流程與設定** 候選建立時保存CameraDistance，其來源是GetLockOnPosition減Camera.GetPosition的長度。max_element的比較先看CenterScore，只有浮點值直接相等才比較CameraDistance。此排序規則寫在SelectTarget，未另外提供平手容許角或距離權重。

**關聯與限制** 原盤點的較近容易被誤解為距離玩家較近，這裡應精確寫成距離攝影機瞄準起點較近。玩家距離仍用於AcquireDistance篩選；即使兩名敵人角度非常接近，只要分數不同仍由角度優先。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L172)。

### F061 左右切換鎖定目標

**實作狀態** 遊戲已接入。

**用途與觸發** 玩家已有鎖定且處於Free3D時，J／L對應的切換訊號或手把右搖桿水平跨過門檻，會透過TryChangeLockOnTarget要求上一個或下一個候選。輸入由角色的獨立操作流程分派。

**流程與設定** InputActions.GetLockTargetSwitchDirection先看按鍵Pressed，再比較右搖桿當前與上一幀X值；只有跨過SwitchStickDeadZone才回傳方向，持續推住不每幀連切。LucianLockOn.ChangeTarget重新建立候選，取得新的ID才更新。

**關聯與限制** 門檻位於lucian.json.lockOn.switchStickDeadZone，快照為0.5。2D模式目前一般輸入分派不執行左右換敵，右搖桿改供子機瞄準；直接API能力不等於每個模式都有相同按鍵接線。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L66)、[Source/Input/InputActions.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L319)。

### F062 目標列表邊界循環

**實作狀態** 遊戲已接入。

**用途與觸發** F061要求換目標時，候選依攝影機相對水平角排序；目前在最右側再向右會回到最左側，最左側向左則回到最右側，避免切換遇到列表端點後沒有反應。

**流程與設定** HorizontalAngle由方向在Camera右向與前向的投影計算atan2，角度相同時依ID排序。找到目前目標的索引後，以模數計算nextIndex或previousIndex，再交回ChangeTarget。若目前ID不在候選中，改用中央優先重新取得。

**關聯與限制** 循環行為寫死於SelectTarget，沒有獨立開關。候選只有一名時結果仍是原ID，ChangeTarget回報未改變；候選每次重新收集，敵人移動可能改變左右順序，沒有保存固定編號列表。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L184)。

### F063 超出保持範圍自動解鎖

**實作狀態** 遊戲已接入。

**用途與觸發** 每幀UpdateLockOn呼叫LucianLockOn.Update。GetTargetPosition找不到符合ReleaseDistance及其他候選條件的原目標時，控制器才處理失效，避免玩家離敵人過遠仍永久鎖住。

**流程與設定** 目標若仍存在且存活，Update直接Clear；這包括距離超限、陣營或玩家模式不再合條件。取得距離與保持距離分開讀自lucian.json.lockOn，角色得知目標過期後也清除動作先行輸入，避免保留舊目標環境下的接續。

**關聯與限制** 因距離離開而失效時不自動挑另一敵人，自動補選只針對目標死亡或移除。目標只是移到鏡頭後方時，GetTargetPosition仍可成立，沒有每幀以Camera前向強制解除的規則。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L37)、[Source/Object/Character/Lucian/LucianCharacter.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L758)。

### F064 目標死亡或移除後自動補選

**實作狀態** 遊戲已接入。

**用途與觸發** 原鎖定ID無法提供有效位置，且ObjectManager已找不到該物件或目標已死亡時，LucianLockOn.Update會重新呼叫SelectTarget，不要求玩家再次按下鎖定鍵。

**流程與設定** 補選使用目前遊戲Camera、AcquireDistance及中央方向排序；找不到候選便把TargetId設為零。這與F063的距離失效分支明確區分。角色端會清理先行輸入，HUD下一次更新可依新ID重新播放鎖定框變化。

**關聯與限制** 新目標可與原目標位於不同方向，只要符合當下條件便可選入，未看到以死者附近距離或原始鎖定群組為準的限制。補選需要有效Camera，且仍不做遮蔽物視線測試；本說明未宣稱實際遊戲已驗證切換手感。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L37)。

### F065 以敵人受傷中心瞄準

**實作狀態** 遊戲已接入。

**用途與觸發** 候選排序、目前目標查詢、子機射擊與鎖定UI都經GetLockOnPosition取得目標位置，使各使用端有共同的瞄準基準，避免直接對地面Transform原點瞄準腳底。

**流程與設定** 函式走訪敵人的Colliders，返回第一個啟用且kind為Hurt的形狀中心；沒有符合者則使用Movement膠囊兩端中點。此基準寫於LucianLockOn.cpp，實際Hurt尺寸由敵人角色資料與碰撞同步決定。

**關聯與限制** 它取第一個有效Hurt，沒有依頭、胸等部位評分，也未提供玩家選擇弱點或子部位的介面。若角色有多個Hurt，容器順序會影響瞄準點；這個空間點與HUD投影後是否在螢幕可顯示範圍仍分開判斷。

**主要實作** [Source/Object/Character/Lucian/LucianLockOn.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianLockOn.cpp#L18)。

