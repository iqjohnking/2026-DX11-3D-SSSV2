# 第 10 章　HUD、設定、音效、輸入與視窗

這些都是 Debug 與 Release 共用的遊戲功能。

## 10.1 HUD

畫面上顯示：玩家 HP 數字、目前可用的操作提示、[鎖定框](01_player_combat.md#111-鎖定的取得維持與解除)（未鎖定時顯示候選框；鎖定時有縮放、旋轉與變色動畫）、精準迴避成功的提示文字，會隨語言設定切換。勝利與 Game Over 的操作見 [9.7](09_scene_flow.md#97-勝利game-over-與重試)。

- **使用技巧**：操作提示直接查詢動作控制器的接續規則，所以提示內容和實際能做的動作永遠一致；提示上的按鍵名稱取自輸入對應表，和實際按鍵是同一份資料；鎖定框把敵人的世界座標投影到螢幕座標（World → Screen）。
- **反擊警告（閃避警告／彈刀警告）**：把敵人身體中心投影到畫面，沿水平與垂直方向繪製十字警示，提示玩家用哪種方式應對這一招。形狀共用，顏色依種類取 `justEvadeColor` 或 `justParryColor`；種類與提前秒數由各招的攻擊資料決定。警示隨倒數向外延伸，最後一段逐漸淡出，繪製順序在其他 HUD 元件之前。 [放電判定與倒數](03_enemies.md#33-近戰放電攻擊) · [警示繪製](../../../Source/UI/HUD/CounterWarningUI.cpp)
- **設定**：`referenceWidth`、`referenceHeight`、`health`、`lockOn`、`counterWarning`、`justEvade`、`victory`、`gameOver`（`game_ui.json`）。`style`、`labels`、`holdSuffix`（`action_hints.json`）。[第 13 章](13_settings_data.md)
- **限制**：沒有血條。目標在畫面外時沒有邊緣指示。
- **實作**：[GameUIManager.cpp](../../../Source/UI/HUD/GameUIManager.cpp)、[HealthUI.cpp](../../../Source/UI/HUD/HealthUI.cpp)、[ActionHintsUI.cpp](../../../Source/UI/HUD/ActionHintsUI.cpp)、[LockOnUI.cpp](../../../Source/UI/HUD/LockOnUI.cpp)、[LucianAction_Hints.cpp](../../../Source/Object/Character/Lucian/Action/LucianAction_Hints.cpp)

Combat HUD 的外觀調整與預覽見 [12.10](12_editor_debug.md#1210-combat-hud-調整與預覽)。放電前的提示音見 [3.3](03_enemies.md#33-近戰放電攻擊)。

## 10.2 著地點提示

角色在空中時，腳下的地面會出現一個圓圈標示正下方的位置，圓圈貼合斜面並淡入淡出。二段跳時會在起跳位置留下一個擴散後消失的圓圈。

- **使用技巧**：往下做表面查詢取得高度與法線（和 Foot IK 共用，見 8.7）；用法線建立切平面讓圖案貼在斜面上；稍微抬高一點避免 Z-fighting。
- **設定**：`texture`、`diameter`、`surfaceOffset`、`searchDepth`、`minimumVisibleHeight`、`jumpAppearSeconds`、`jumpLifetimeSeconds`、`jumpStartDiameter`、`jumpEndDiameter`（`ground_indicator.json`）。[第 13 章](13_settings_data.md)
- **限制**：標示的是「正下方」，不是預測的落點。
- **分工**：一般腳下提示由 `PlayerGroundIndicator` 管理，二段跳殘留圈由 `DoubleJumpCircles` 管理；兩者共用 `SpriteBase`／`SpriteRenderer` 的圖形機制。
- **實作**：[PlayerGroundIndicator.cpp](../../../Source/Object/Character/PlayerGroundIndicator.cpp)、[DoubleJumpCircles.cpp](../../../Source/Object/Character/DoubleJumpCircles.cpp)

## 10.3 暫停選單與 Photo Mode

暫停時世界停止更新，選單有繼續、選項、拍照模式、回標題。Photo Mode 可以自由移動鏡頭，並可隱藏 HUD。選單操作仍由 `PauseMenu` 處理，View 準備色塊，GPU 資源與批次送出由 [PauseMenuRenderer](../../../Source/Graphics/UI/PauseMenuRenderer.cpp) 處理。

- **使用技巧**：暫停是「跳過世界更新」而不是停止整個主迴圈；開關選單的那一幀也算暫停，避免同一次按鍵又觸發遊戲動作；Photo Mode 另建一個自由鏡頭控制器，離開時還原原本的鏡頭；選單用狀態機管理各頁面。
- **設定**：`style`、`colors`、`options`、`photoCamera`、`bgmDucking`（`pause_menu.json`）。[第 13 章](13_settings_data.md)
- **限制**：沒有截圖存檔功能。著地點提示不屬於 HUD，隱藏 HUD 時仍會出現在畫面上。
- **實作**：[PauseMenu.cpp](../../../Source/UI/Pause/PauseMenu.cpp)、[Game.cpp](../../../Source/Core/Game.cpp)、[CameraManager.cpp](../../../Source/Camera/CameraManager.cpp)

## 10.4 玩家偏好設定

Options 分為 Camera、Audio、Display 三頁。Display 可選視窗模式、內部渲染解析度、FPS 上限、陰影品質與裙子方案。FPS 上限有 30、60 和不限，可重設單項或整頁。

- **使用技巧**：選項與可選值由共用表產生。一般變更會在關閉選單時一併儲存，視窗模式或解析度套用成功時則立即儲存。
- **限制**：玩家偏好只是倍率與選擇，不會改寫關卡作者的設定。沒有按鍵重新綁定。
- **實作**：[PlayerPreferences.cpp](../../../Source/Core/Preferences/PlayerPreferences.cpp)、[PlayerPreferencesController.cpp](../../../Source/Core/Preferences/PlayerPreferencesController.cpp)（設定的正本、套用、儲存與等待視窗切換的畫面設定）、[PauseMenu.cpp](../../../Source/UI/Pause/PauseMenu.cpp)
- **設定**：`windowMode`、`resolution`、`frameLimit`、`shadowQuality`、`skirtMotion`（`config/player_preferences.json`）。[第 13 章](13_settings_data.md)

## 10.5 音效播放

音效用名稱播放，名稱對應的檔案、分類、音量、是否循環都寫在資料檔。短音效發出後自己播完；BGM、蓄力聲這類要控制的聲音由持有者保存，可以停止或查詢是否播完。腳步聲有多個素材隨機挑選並隨機變速。

- **使用技巧**：XAudio2（每次播放建立一個 SourceVoice）；WAV 自行解析（RIFF 區塊，PCM 8／16／24／32 bit 與 float）；One-shot 由管理器每幀回收已播完的；同名多素材 + 隨機播放速度避免重複感；動作事件開始的循環聲會跟著動作或階段結束而停止。
- **設定**：`files`、`category`、`loop`、`volume`、`minSpeed`、`maxSpeed`（`sounds.json`）。[第 13 章](13_settings_data.md)
- **限制**：只支援 WAV。沒有 3D 空間音效與距離衰減。暫停遊戲不會暫停音效。
- **實作**：[SoundManager.cpp](../../../Source/Audio/SoundManager.cpp)、[SoundData.cpp](../../../Source/Audio/SoundData.cpp)、[AudioSource.cpp](../../../Source/Audio/AudioSource.cpp)

## 10.6 音量與 BGM 壓低

最終音量 = 音效本身的音量 × 分類音量（BGM 或 SE）× 主音量。暫停與勝利演出期間 BGM 會被壓低（Ducking）。場景要求播放的 BGM 如果已經在播，就不會從頭重播。

- **使用技巧**：分層音量相乘；Ducking 只是另一個乘在 BGM 上的倍率，不會改到玩家設定。
- **設定**：`volume`（`sounds.json`）。`bgmDucking`（`pause_menu.json`、`victory.json`）。`masterVolume`、`bgmVolume`、`seVolume`（`config/player_preferences.json`）。[第 13 章](13_settings_data.md)
- **限制**：Ducking 是直接切換倍率，沒有漸變。
- **實作**：[SoundManager.cpp](../../../Source/Audio/SoundManager.cpp)、[Game.h](../../../Source/Core/Game.h)

## 10.7 輸入

鍵盤、滑鼠、手把先被整理成「操作」（移動、跳躍、輕攻擊…），遊戲程式只讀操作，不直接讀按鍵。每個操作有按下、按住、放開三種狀態。手把支援 RB + 按鍵的組合鍵，熱插拔也能正常運作。

- **使用技巧**：Microsoft GameInput API；Input Action 抽象層（一張綁定表，同時供操作提示使用）；按下／放開用本幀與前幀比較做邊緣偵測；搖桿死區 0.08（左右搖桿共用、逐軸判斷）、斜向輸入正規化（斜走不會比較快）；右搖桿防回彈（Anti-Snapback：大幅推動後 35 毫秒內，反向的輸入視為彈簧回彈雜訊並歸零，用實時間計算，不受慢動作影響）；組合鍵用過的主鍵要等放開才恢復普通功能；裝置連接通知在背景執行緒只排進佇列，由主執行緒處理。
- **限制**：按鍵對應固定。必殺、道具、自爆等只有輸入入口。滑鼠滾輪沒有對應的遊戲動作，但會被視為鍵鼠活動，影響提示圖示的裝置判定。
- **實作**：[InputManager.cpp](../../../Source/Input/InputManager.cpp)、[InputActions.cpp](../../../Source/Input/InputActions.cpp)

操作提示也會使用最近操作的輸入裝置。圖示切換與文字標記格式見 [10.10](#1010-ui-文字與輸入提示)。

## 10.8 輸入的隔離與防誤觸

視窗失去焦點再回來時，原本按著的鍵不會被當成重新按下。選單開啟時遊戲操作無效，反之亦然。Debug 版的 ImGui 視窗取得鍵盤或滑鼠時，遊戲不會收到那些輸入。

- **使用技巧**：恢復焦點的第一幀把「前幀狀態」設成等於「本幀狀態」，就不會產生按下邊緣；輸入模式（Player／Menu）互斥；ImGui 的 WantCapture 旗標用來遮蔽遊戲輸入。
- **實作**：[InputManager.cpp](../../../Source/Input/InputManager.cpp)、[Game.cpp](../../../Source/Core/Game.cpp)

## 10.9 視窗與執行環境

F11 在視窗與無邊框全螢幕之間切換。內部解析度有 720p、900p、1080p、1440p、2160p，可選上限依螢幕而定。F11 會依目前螢幕選用解析度。全螢幕外框使用整個螢幕範圍，內部渲染畫面保持比例再縮放到輸出尺寸。

套用失敗時會嘗試還原視窗與渲染尺寸。若無法還原視窗狀態或渲染尺寸，或調整輸出尺寸後無法取得可用的繪製目標，程式會回報 DX11 錯誤並結束。

- **使用技巧**：用 `ClipCursor` 限制視角操作時的游標範圍。支援 Per-Monitor DPI Aware V2，DXGI 優先使用高效能 GPU。視窗會停用輸入法，關閉前會顯示確認。
- **設定**：`windowMode`、`resolution`、`frameLimit`（`config/player_preferences.json`）。[第 13 章](13_settings_data.md)
- **實作**：[視窗與還原](../../../Source/Core/Application.cpp) · [渲染尺寸](../../../Source/Core/Game.cpp) · [顯示縮放](../../../shader/DisplayScalePS.hlsl)

## 10.10 UI 文字與輸入提示

包含 `!input(動作名稱)` 的提示文字會展開成對應的按鍵或按鈕圖示。圖示依最近使用的裝置切換為鍵鼠或手把。標題、暫停選單、動作派生、關卡讀取失敗、勝利、Game Over 與 Result 使用這套提示。

- **設定**：`textures`、`keyboardMouseTextures`、`iconTextGapRatio`、`promptGapRatio`（`gamepad_icons.json`）。`prompt.returnToTitle`、`prompt.loadErrorReturnToTitle`、`prompt.holdForResult`、`prompt.retry`、`hud.justEvade` 等（`ui_text.json`）。`labels`、`holdSuffix`（`action_hints.json`）。[第 13 章](13_settings_data.md)
- **實作**：[輸入裝置判定](../../../Source/Input/InputActions.cpp) · [提示文字與圖示](../../../Source/UI/Elements/GamepadIcons.cpp) · [動作派生提示](../../../Source/UI/HUD/ActionHintsUI.cpp)
