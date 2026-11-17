# 第十四章 輸入、視窗與執行環境

本章涵蓋 F236 至 F251。Windows 訊息及視窗生命週期由 Application 管理，InputManager 每幀讀硬體，InputActions 再轉成玩家、選單與攝影機的操作訊號。Game 決定目前輸入模式與更新順序，角色控制器才決定如何回應。

輸入處理與遊戲行為需要分開確認。資料表內仍有互動、道具、必殺及自爆等預留訊號，本章會明確標示。手把組合鍵仲裁已具備，不表示對應技能全部完成。Debug 的 ImGui 輸入占用也與 Release 遊戲操作區分。

以下依固定版本靜態閱讀，硬體連接、DPI、多螢幕及視窗切換效果沒有在本次工作中實機驗證。

### F236 GameInput 鍵盤輸入

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　每幀 InputManager 用 Microsoft GameInput 取得最新鍵盤 reading，先保存前一幀狀態，再清空並填入目前按下的 Virtual Key。InputActions 統一把 WASD、Space、H、U 等轉成移動及動作訊號，角色與選單讀取操作名稱，無須各自直接查詢 Windows 鍵盤。

**設定、關聯與限制**　按鍵對應目前固定在 InputActions.cpp，共用按鍵表同時供操作提示使用，沒有玩家自訂按鍵檔。多個鍵盤按種類彙整讀取。限制是每幀查最新狀態，兩幀之間完整按下又放開的極短操作可能漏掉，尚無完整歷史事件佇列重播。

[主要實作 InputManager.cpp 第 161 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L161)

### F237 滑鼠按鍵、移動與滾輪差值

**實作狀態**　遊戲已接入，滾輪差值屬共用輸入能力。

**用途、觸發與流程**　ReadMouse 保存按鍵狀態，並以 GameInput 累積位置減去前次位置取得 DeltaX、DeltaY、WheelX 與 WheelY。第一次成功讀取或失去 reading 後不計差值，避免把累積量當成本幀移動。InputActions 使用按鍵進行攻擊及鏡頭拖曳，以位移差值控制視角。

**設定、關聯與限制**　實際操作包括左鍵輕攻擊、右鍵重攻擊、CameraLookDelta 與 MouseLookDelta；滑鼠被工具占用時對應動作會清空。盤點修正，滾輪已被讀取保存，但 InputActions 沒有把它映射成遊戲操作，不能因此宣稱已有滾輪縮放鏡頭功能。滑鼠位移是距離，視角端不再乘時間。

[主要實作 InputManager.cpp 第 176 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L176)

### F238 手把按鈕、類比搖桿與扳機

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　InputManager 為已連接控制器保存本幀及前幀標準 Gamepad 狀態，包含按鈕、左右搖桿與扳機。InputActions 選第一支標準手把，左搖桿移動、右搖桿鏡頭或子機瞄準，A/X/Y 對應跳躍與攻擊，LT 鎖定、RT 閃避，選單另用共用訊號處理。

**設定、關聯與限制**　裝置讀取失敗時清回中立，避免舊輸入卡住。一般遊戲不合算多支手把，也沒有每位玩家的裝置分配；專案仍是單玩家操作。組合鍵表還保留未完成必殺、道具及自爆輸入，按鍵有對應並不代表那些效果已實裝，見 F241。

[主要實作 InputManager.cpp 第 198 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L198)

### F239 按下、按住與放開狀態

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　SetButton 合併鍵盤、滑鼠及手把來源，分別產生 IsDown、IsPressed 與 IsReleased。按住可支援蓄力、抓子機與繼續跑步，剛按下用來起招及開關，放開則用於結束保持。查詢不消耗訊號，因此同一幀多個系統能取得一致的操作狀態。

**設定、關聯與限制**　邊緣來自本幀與前幀比較，並保存前次 Action 狀態，使裝置拔除仍能交付放開。焦點切換另用重設旗標避免誤判，詳見 F243。動作層再依接續規則安排優先權與緩衝；輸入層本身不決定本次攻擊會接第二段或旋轉派生。

[主要實作 InputActions.cpp 第 119 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L119)

### F240 搖桿死區與斜向輸入限制

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　InputActions 對每個搖桿軸套用絕對值小於 0.15 就歸零的死區，降低回中漂移。取 Move 時合併鍵盤與手把，若向量長度超過一就正規化，避免斜向及多來源疊加跑得更快；CameraLook 則將每軸限制在負一到一。

**設定、關聯與限制**　死區與扳機按下門檻目前是程式內常數，扳機門檻為 0.5。此為逐軸切除，沒有圓形死區或死區後重新映射全量程。小於一的移動量會保留，供角色調整移動；實際速度與步態還要看第一章的行動規則。鎖定目標切換另使用自己的門檻邊緣判斷。

[主要實作 InputActions.cpp 第 107 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L107)

### F241 手把組合鍵與主按鍵占用

**實作狀態**　輸入仲裁已接入，組合技效果仍預留。

**用途、觸發與流程**　右肩鍵作修飾鍵時，InputActions 只在主鍵新按下或組合已持續的情況啟動組合。用過的 X、Y 或右搖桿按下會加入 consumed 集合，直到主鍵放開才解除，避免放開修飾鍵後同一個按住動作突然變成普通攻擊或鏡頭復位。

**設定、關聯與限制**　目前表內組合是 Special1、PodProgram 與 SelfDestruct。盤點修正，這些組合的輸入辨識與抑制普通操作已具備，對應必殺與自爆效果仍未完成；一般互動及道具也有預留按鍵。此能力應計為輸入規則，不能當作三個已完成戰鬥技能。

[主要實作 InputActions.cpp 第 236 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputActions.cpp#L236)

### F242 輸入裝置連接與拔除

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　初始化登錄 GameInput 裝置通知，非同步 DeviceChanged 只將連接或斷開事件放進受鎖保護的佇列。下一次主執行緒 Update 再取出通知，新增裝置或移除原裝置，使輸入輪詢中的控制器容器不會被背景回呼直接改動。

**設定、關聯與限制**　裝置清單以 GameInput 裝置識別比對，結束時先取消通知再釋放資料。即使遊戲輸入目前停用，連接變更仍會處理，返回遊戲時清單可保持正確。這裡沒有玩家裝置選單、重映射或多人配對流程，實際操作依 F238 選第一支標準手把。

[主要實作 InputManager.cpp 第 64 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L64)

### F243 失焦清除與恢復防誤觸

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Application 收到 WM_ACTIVATEAPP 時通知 InputManager 是否啟用。狀態切換會清除鍵盤、滑鼠與手把快取；恢復後第一次讀取把前幀設為等於目前狀態，因此原本一直按住的按鍵保留 Down，卻不被當成新的 Pressed。滑鼠差值也歸零，避免突然轉頭。

**設定、關聯與限制**　關閉確認對話同樣停用輸入，結束後按前景狀態恢復。主迴圈同時重設時計，防止系統停頓累積成過大的下一幀時間。這是輸入連續性處理，沒有表示失焦時世界一定自動開啟暫停選單；更新是否繼續由視窗最小化與 Game 流程決定。

[主要實作 InputManager.cpp 第 106 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Input/InputManager.cpp#L106)

### F244 選單與遊戲操作的輸入隔離

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Game 在暫停選單處理前依目前畫面選擇 InputMode。InputActions 讓 Player 與 Menu 的動作查詢互斥，Game 又將開啟、關閉或返回標題的那一幀視為暫停幀，跳過世界更新，避免 A 確認同時起跳、Y 重設同時重攻擊或 Esc 關閉時又觸發另一層。

**設定、關聯與限制**　隔離主要依輸入分類及單幀更新順序完成，沒有替每個按鍵建立永久消耗紀錄。暫停命令、攝影機與開發快捷鍵另由使用端控制。選單處於 Photo Mode 時仍可用自由鏡頭，但角色動作不跟著更新；設定與 UI 行為見第十二章。

[主要實作 Game.cpp 第 703 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L703)

### F245 ImGui 輸入占用處理

**實作狀態**　僅 Debug 已接入。

**用途、觸發與流程**　Debug 的 Game 先從 DebugManager 取得鍵盤與滑鼠是否被工具占用，再交給 InputActions。被占用的鍵盤不產生角色與選單訊號，滑鼠按鍵及位移也可分別屏蔽；F2 與 F3 特意保留，方便編輯輸入框取得焦點時仍能開關工具。

**設定、關聯與限制**　Release 不建立這組 ImGui 攔截流程。只開啟 F3 並不等於自動停用所有手把或暫停世界，攔截依鍵盤、滑鼠的實際 capture 狀態。編輯模式的場景點選及放置另檢查 UI 視窗與右鍵狀態。這個機制與 F244 遊戲選單的 InputMode 相互配合。另有原索引未獨列的 Debug F8 玩家死亡測試，訊號由本層產生，Game 在遊戲流程允許時施加致命傷。

[主要實作 Game.cpp 第 214 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L214)
[F8 玩家死亡測試使用端](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L349)


### F246 游標隱藏與範圍限制

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　主迴圈依 Game.IsMouseLookActive、輸入啟用及關閉對話狀態，呼叫 UpdateMouseCapture。啟用時把客戶區轉成螢幕座標並 ClipCursor，將游標隱藏；停止操作、失焦或最小化時解除限制並恢復箭頭，WM_SETCURSOR 也維持客戶區內的隱藏狀態。

**設定、關聯與限制**　第三人稱視角、Photo Mode 右鍵拖曳與編輯鏡頭由各使用端決定何時需要限制。此處把游標限制在視窗範圍，沒有持續將它重設到中心；滑鼠相對移動由 GameInput 差值提供。取得客戶區或座標轉換失敗時保留安全返回，不能宣稱永遠成功擷取。

[主要實作 Application.cpp 第 364 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L364)

### F247 視窗與無邊框模式切換

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　F11 的 WM_KEYDOWN 在排除按鍵重複後呼叫 ToggleFullscreen。進入前保存原本視窗矩形，切換成 Popup 樣式並設為固定 1920×1080，返回時恢復原位置與尺寸。WM_SIZE 隨後通知 Game 重建畫面目標，切換完成後重設主迴圈時計。

**設定、關聯與限制**　一般視窗客戶區為 1280×720，尺寸目前寫在 Application 常數。盤點修正，這是無邊框模式且直接設在桌面座標零零，未看到依目前螢幕查詢 monitor 範圍的實作。沒有獨占全螢幕、任意解析度清單或內部渲染比例，不能把名稱 Fullscreen 解讀成 DXGI 獨占模式。

[主要實作 Application.cpp 第 169 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L169)

### F248 固定畫面比例與 DPI 變更

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　建立視窗時使用 Per Monitor Aware V2，必要時退回舊 DPI-aware 呼叫，以指定客戶區像素調整外框大小。收到 WM_DPICHANGED 後使用建議位置，重新算一般視窗外框並套用固定尺寸；系統選單的縮放與最大化命令會被擋下，維持既定十六比九畫面。

**設定、關聯與限制**　目前兩組固定像素尺寸由 Application 管理，WM_SIZE 再同步 Renderer、文字目標及後處理資源。這裡處理 Windows 視窗與渲染目標，不提供 UI 文字自動排版或任意比例 letterbox。移到不同 DPI 螢幕後的實際視覺結果仍需要遊戲內人工驗證。

[主要實作 Application.cpp 第 199 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L199)

### F249 遊戲視窗停用 IME

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Application 建立視窗後用 ImmAssociateContextEx 解除輸入法關聯，語言變更時再次解除，並攔截 IME 組字與輸入訊息。專案目前沒有玩家文字輸入欄，因此這能避免玩遊戲時意外出現組字視窗或輸入法狀態影響操作，Debug 的 ImGui 也有對應輸入法設定。

**設定、關聯與限制**　這個行為針對本遊戲視窗，沒有全系統關閉使用者的輸入法。若未來加入聊天、命名或文字欄位，就需要重新安排組字與焦點流程。文字渲染能顯示中文與日文，和是否允許 IME 輸入是不同能力；本項不能被理解成已具備多語文字輸入。

[主要實作 Application.cpp 第 48 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L48)

### F250 關閉視窗與 Alt+F4 確認

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　WM_CLOSE 先釋放滑鼠限制、停用輸入並標記正在確認，顯示預設選否的 Yes/No 對話。選是才送出結束訊息；取消則依目前前景狀態恢復輸入並重設時計，回到遊戲。旗標防止對話期間的重複關閉訊息再疊一個確認框。

**設定、關聯與限制**　這條流程同時涵蓋視窗關閉按鈕、Alt+F4 及遊戲提出的 ExitRequest。它是程式離開確認，沒有進度存檔或未保存關卡草稿的合併保證；編輯器的未儲存提示有獨立流程。只有確認後主迴圈才進入明確的 Shutdown 與資源釋放順序。

[主要實作 Application.cpp 第 314 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Application.cpp#L314)

### F251 優先選擇高效能硬體 GPU

**實作狀態**　遊戲已接入。

**用途、觸發與流程**　Renderer 初始化時嘗試 IDXGIFactory6，依 High Performance 偏好列舉 Adapter；舊環境則依一般列舉順序。跳過軟體裝置，逐個嘗試建立 Feature Level 11.0 的 D3D11 裝置，第一個成功者即為實際 GPU，並保存名稱供 Performance 視窗顯示。

**設定、關聯與限制**　Application 另外匯出 NVIDIA 與 AMD 的高效能偏好提示。這是裝置建立策略，沒有執行中換 GPU 或使用者選卡介面；系統與驅動仍可能影響列舉結果。所有硬體都不支援或建立失敗時回報錯誤，這條一般初始化流程沒有自動退回 WARP 的分支。

[主要實作 Renderer.cpp 第 43 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Device/Renderer.cpp#L43)

