# 第十二章 HUD、暫停與玩家設定

本章涵蓋 F208至F225。HUD 由 GameScene 組合當前玩家與關卡狀態，交給 GameUIManager 顯示；暫停與偏好由 Game 統一協調。這些遊戲功能在 Debug 與 Release 共用。

一般畫面的主要流程為讀取玩家狀態、收集操作提示、更新鎖定框，再依勝利／Game Over／一般遊戲分支繪製。暫停流程則先將輸入切成 Menu，略過世界更新，再處理選項、Photo Mode 及保存。戰鬥條件參見第二章，鎖定選擇參見第四章，著地表面查詢參見第十章。

### F208 玩家體力顯示

**實作狀態**　遊戲已接入

**用途與流程**　讓玩家直接看見目前與最大體力。GameScene 從目前玩家取得 Health／MaxHealth，交給 GameUIManager，再由 HealthUI::Draw 組成 HP 數字文字並提交 TextRenderer。

**設定位置**　assets/settings/game_ui.json 的 health 控制位置、字級、顏色與文字陰影；UI 依參考解析度等比例縮放。

**關聯與限制**　目前呈現是數字文字，沒有額外的血條、受傷延遲條或回復動畫。勝利與 Game Over 畫面使用自己的顯示分支；體力的實際扣減由角色戰鬥系統負責，UI 不修改數值。

**主要實作**　[Source/UI/HUD/HealthUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/HealthUI.cpp#L13)

### F209 依動作規則顯示操作提示

**實作狀態**　遊戲已接入

**用途與流程**　提示目前按鍵會觸發哪個動作。GameScene 收集 Lucian 的 ActionHints；LucianActionController::GetActionHints 使用與正式輸入相同的接續規則、開始條件及緩衝窗口，選出能立即開始或可接受先行輸入的動作。

**設定位置**　提示文字、版面、行距與顏色來自 assets/settings/action_hints.json；動作條件來自 lucian.json。

**關聯與限制**　提示查詢不消耗跳躍次數或先行輸入。只提供已列入 HintId 對應的動作，並非每個內部狀態都有提示；角色無法接受操作時清空提示。

**主要實作**　[Source/Object/Character/Lucian/Action/LucianAction_Hints.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_Hints.cpp#L42)

### F210 提示與實際按鍵共用對應資料

**實作狀態**　遊戲已接入

**用途與流程**　避免畫面文字與實際控制配置分離。ActionHintsUI::Draw 對每個提示呼叫 InputActions::GetBindingSources，再由 AppendBinding 組成鍵盤、滑鼠或手把名稱；持續操作會額外附上長按文字。

**設定位置**　action_hints.json 的 inputNames、bindingPrefix、bindingSeparator、bindingSuffix 與 holdSuffix 決定顯示方式。

**關聯與限制**　同一操作的多個有效來源可以一起列出。目前沒有玩家重新綁定按鍵的介面，也沒有依最後使用裝置只顯示一套圖示的判定；本項是共享對應表的文字顯示能力。

**主要實作**　[Source/UI/HUD/ActionHintsUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/ActionHintsUI.cpp#L30)

### F211 未鎖定目標的候選框

**實作狀態**　遊戲已接入

**用途與流程**　在尚未鎖定時顯示下一個可能選取的敵人。GameScene 傳入 LockOnCandidatePosition；LockOnUI::Draw 在沒有正式鎖定位置時採用候選位置，再以 Camera::ProjectToScreen 換成畫面座標。

**設定位置**　game_ui.json 的 lockOn 提供貼圖、起始尺寸與顏色；候選選擇規則則由 F057至F065 的鎖定系統管理。

**關聯與限制**　候選框只是選敵結果的視覺提示，不負責查找敵人，也不保證敵人沒有被牆遮住。投影失敗便不繪製，畫面外目標的邊緣指示仍是 TODO。

**主要實作**　[Source/UI/HUD/LockOnUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/LockOnUI.cpp#L38)

### F212 鎖定框的尺寸旋轉與變色演出

**實作狀態**　遊戲已接入

**用途與流程**　提供鎖定成功與換目標的視覺回饋。LockOnUI::Update 偵測 targetId 改變時歸零計時，Draw 將時間除以 AnimationSeconds，線性插值尺寸、顏色與旋轉角度，最後以中心 Pivot 繪製 Sprite。

**設定位置**　game_ui.json 的 startSize、lockedSize、startColor、lockedColor、rotationDegrees 與 animationSeconds 控制表現。

**關聯與限制**　同一目標持續鎖定不會每幀重播。剛鎖定而 Update 尚未收到新 ID 的一幀先採起始樣式，避免直接跳到完成外觀。UI 演出不改變角色轉向或攝影機鎖定。

**主要實作**　[Source/UI/HUD/LockOnUI.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/LockOnUI.cpp#L26)

### F213 精準迴避成功提示

**實作狀態**　遊戲已接入

**用途與流程**　玩家成功精準迴避時顯示 JUST EVADE。角色保存訊息剩餘時間，GameScene 將 IsJustEvadeMessageVisible 傳入 UI，GameUIManager::Draw 在一般 HUD 分支內以置中文字輸出。

**設定位置**　lucian.json 的 justEvade.messageSeconds 控制持續時間；game_ui.json 的 justEvade 控制字級與垂直位置。

**關聯與限制**　成功判定及同一次迴避去重由 F042 負責。文字本身目前寫在程式內，並未從設定檔取得；此處字級直接使用設定值，沒有與 HealthUI 相同的 reference scale 乘法。

**主要實作**　[Source/UI/HUD/GameUIManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/HUD/GameUIManager.cpp#L103)

### F214 玩家下方的著地點表示

**實作狀態**　遊戲已接入

**用途與流程**　幫助辨識空中角色下方可能落到的表面。PlayerGroundIndicator::Update 從玩家位置向下查詢表面，限定最高搜尋位置在腳下附近，選出範圍內最高表面；角色離地且高度達門檻才開始顯示。

**設定位置**　assets/settings/ground_indicator.json 的 searchDepth、surfaceTolerance、minimumVisibleHeight 與 texture 決定搜尋及圖案。

**關聯與限制**　玩家死亡、查無表面或已接地時隱藏或開始淡出。搜尋使用 EnvironmentSurfaceQuery，涵蓋已登錄的地形表面；這是腳下位置提示，不是完整預測水平慣性後的未來落點。

**主要實作**　[Source/Object/Character/PlayerGroundIndicator.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayerGroundIndicator.cpp#L115)

### F215 著地點貼地與淡入淡出

**實作狀態**　遊戲已接入

**用途與流程**　讓腳下標記貼合斜面並平順出現。Update 保存 SurfaceHit 的位置與法線，加上 SurfaceOffset 避免深度重疊，再依顯示狀態推進不透明度；Draw 以法線建立切平面，把圖案轉到該表面。

**設定位置**　ground_indicator.json 的 diameter、surfaceOffset、fadeInSeconds、fadeOutSeconds、color 與 rotationRadiansPerSecond 控制外觀。

**關聯與限制**　圖案角度按時間旋轉，不跟角色每次轉身一同旋轉。標記仍接受場景深度遮擋；無表面時不繪製一般腳下圈，二段跳殘留圓圈則另行管理。

**主要實作**　[Source/Object/Character/PlayerGroundIndicator.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayerGroundIndicator.cpp#L142)

### F216 二段跳位置圓圈

**實作狀態**　遊戲已接入

**用途與流程**　把二段跳的發生位置留在空間中。PlayerGroundIndicator::Update 偵測 HasDoubleJumpedThisFrame 的開始邊緣，以 GetJumpStartPosition 建立 JumpCircle；之後逐一增加年齡並刪除超過壽命的圈。

**設定位置**　ground_indicator.json 的二段跳圓圈尺寸、出現時間及存活時間等欄位控制擴張與消失。

**關聯與限制**　Draw 使用建立時的世界座標與高度，因此不追蹤角色或地面。角色死亡會清除所有圈；圓圈只有視覺用途，不提供平台、二段跳回復或任何碰撞效果。

**主要實作**　[Source/Object/Character/PlayerGroundIndicator.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/PlayerGroundIndicator.cpp#L130)

### F217 暫停與恢復遊戲

**實作狀態**　遊戲已接入

**用途與流程**　Game::UpdatePauseMenu 在 Game 場景收到 Pause 輸入時開啟選單。Game 將該幀判為 isPauseFrame，略過角色、子彈、碰撞及一般世界推進；Resume 關閉選單並恢復 BGM Ducking。

**設定位置**　暫停的操作對應來自 InputActions，選單資料由 assets/settings/pause_menu.json 載入。

**關聯與限制**　開啟及關閉選單的當幀同樣停止世界，並改用 Menu 輸入模式，避免一次按下同時攻擊或跳躍。聲音管理與必要 UI 仍更新；這不是將整個主迴圈或渲染停止。

**主要實作**　[Source/Core/Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L297)

### F218 暫停選單的選擇返回與確認

**實作狀態**　遊戲已接入

**用途與流程**　PauseMenu 使用 MainMenu、Options、PhotoMode 與確認畫面等狀態。上下移動選擇並循環，確認執行 Photo、Options、Resume 或 Title；返回標題與重設都先進入預設否的確認畫面。

**設定位置**　pause_menu.json 提供選單版面與各選項範圍，實際按鍵由 InputActions 的 Menu 系列操作供應。

**關聯與限制**　選單以按下邊緣推進，目前未見長按自動重複捲動。Pause 鍵在多數子頁可直接回遊戲；Photo Mode 的 Pause／Back 先回主選單。Title 確認成功後由 Game 預約場景切換。

**主要實作**　[Source/UI/Pause/PauseMenu.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/Pause/PauseMenu.cpp#L47)

### F219 Photo Mode 自由攝影機

**實作狀態**　遊戲已接入

**用途與流程**　從暫停主選單要求 BeginPhoto，Game 交給 CameraManager 建立獨立 FreeCameraController，成功後才切換 PhotoMode。世界維持暫停，UpdatePhotoMode 只以實時間更新相機，支援移動、升降與旋轉。

**設定位置**　pause_menu.json 的 photoCamera 提供自由鏡頭設定，操作使用共用 CameraMove／CameraLook 等輸入。

**關聯與限制**　離開時 EndPhotoMode 還原原本相機。Debug 的 F1 編輯模式啟用時會拒絕 Photo Mode，避免兩個自由鏡頭狀態交疊。此模式沒有實作截圖檔案儲存或攝影濾鏡介面。

**主要實作**　[Source/Camera/CameraManager.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Camera/CameraManager.cpp#L312)

### F220 Photo Mode 隱藏與顯示 HUD

**實作狀態**　遊戲已接入

**用途與流程**　在 PhotoMode 中收到 MenuToggleHud 便反轉 m_IsHudVisible。Game::Draw 以此值決定是否繪製場景 UI，PauseMenuView 在 HUD 隱藏時也略過攝影模式的標題及操作說明。

**設定位置**　預設鍵盤 H 與手把 Y 經 InputActions 轉成操作；顯示狀態保存在本次 PauseMenu 生命週期中。

**關聯與限制**　關閉或重新開啟暫停選單會恢復顯示。著地點屬於較早繪製的 World Overlay，沒有被同一個 HUD 條件包住，可能仍留在照片構圖內；此差異需與一般螢幕 HUD 分開理解。

**主要實作**　[Source/UI/Pause/PauseMenu.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/Pause/PauseMenu.cpp#L55)

### F221 攝影機偏好設定

**實作狀態**　遊戲已接入

**用途與流程**　Options 的 Camera 頁從 PreferenceBinding 表建立項目，包含 VIEW MOVE + AUTO ROTATE、搖桿與滑鼠各自的 X／Y 反轉及感度。修改後先提出 proposed 設定，再由 Game::ApplyPlayerPreferences 驗證並交給 CameraManager。

**設定位置**　項目範圍與步距來自 pause_menu.json，玩家選擇存於 config/player_preferences.json 的 camera。

**關聯與限制**　這些是玩家倍率及控制偏好，不覆寫關卡 Camera Profile 的作者原值。切換或還原遊戲控制器時仍重新套用偏好；與 F092 的鏡頭操作機制共用同一實作。

**主要實作**　[Source/Core/Preferences/PlayerPreferences.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Preferences/PlayerPreferences.cpp#L17)

### F222 主音量 BGM 與 SE 選項

**實作狀態**　遊戲已接入

**用途與流程**　Audio 頁提供 MasterVolume、BgmVolume 與 SeVolume。選單左右調整後回傳 PreferencesChanged，Game 將三個值交給 SoundManager，既有音源會透過音量重新套用路徑反映變更。

**設定位置**　pause_menu.json 的 options 定義合法範圍與步距，player_preferences.json 的 audio 保存玩家值。

**關聯與限制**　BGM 與 SE 是分類倍率，還會與每個音效本身的設定音量及主音量相乘。暫停時額外的 BGM Ducking 另行套用，選項不會直接取消 Ducking。音效底層詳見第十三章。

**主要實作**　[Source/Core/Game.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L692)

### F223 陰影品質與裙子運動方案選項

**實作狀態**　遊戲已接入

**用途與流程**　Display 頁提供 OFF／LOW／STANDARD／HIGH 陰影品質及 CLOTH／BONE 裙子運動方案。陰影先由 ShadowMapPass 驗證並建立需要的資源；裙子選擇在世界更新前交給玩家，切換到對應模擬方案。

**設定位置**　選項對應表位於 PlayerPreferences，範圍由 pause_menu.json 定義，結果存入偏好檔的 display。

**關聯與限制**　陰影值 -1 可繼承作者品質，選單顯示時再換成實際值。陰影資源套用失敗時整筆 proposed 偏好不採用。裙子方案只選擇已實作模擬，沒有更換裙子模型。

**主要實作**　[Source/Core/Preferences/PlayerPreferences.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Preferences/PlayerPreferences.cpp#L14)

### F224 設定頁切換與重設

**實作狀態**　遊戲已接入

**用途與流程**　Options 可用上一頁／下一頁切換 Camera、Audio、Display；頁面到邊界時以 clamp 停住。Reset Item 與 Reset Page 會進確認畫面，同意後將單項或整頁還原為 PlayerPreferencesData 的中性預設值。

**設定位置**　操作分別對應 Q／E 或 LB／RB、R 或 Y、T 或 X；欄位值與有效區間仍由共用 Binding 及 Option 表管理。

**關聯與限制**　重設不等於重新讀取作者 JSON，也不刪除偏好檔。重設後仍以 PreferencesChanged 走正式套用，成功才標記待保存；重設頁面不影響其他頁的設定。

**主要實作**　[Source/UI/Pause/PauseMenu.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/UI/Pause/PauseMenu.cpp#L111)

### F225 本機玩家偏好保存

**實作狀態**　遊戲已接入

**用途與流程**　初始化時 PlayerPreferences::Load 解析 config/player_preferences.json；選項修改成功後 Game 只標記 dirty，關閉選單或清理世界時才 SavePreferencesIfDirty，避免每次滑動都寫檔。

**設定位置**　檔案經 AssetPath 以執行檔位置解析，使用 formatVersion 1，依 camera、audio、display 分組；不存在時使用中性預設。

**關聯與限制**　儲存前也會解讀既有檔案，壞檔保留並回報，不以新值蓋過。保存失敗保持 dirty，後續清理或關閉時可重試。它只保存玩家偏好，不保存角色位置、關卡進度或敵人狀態。

**主要實作**　[Source/Core/Preferences/PlayerPreferences.cpp](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Preferences/PlayerPreferences.cpp#L168)

