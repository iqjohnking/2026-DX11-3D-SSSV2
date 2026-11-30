# 操作提示改用手把圖示

紀錄日期為 2026-11-26。這一版固定用白色 Switch 手把圖示呈現操作提示。鍵盤和滑鼠仍照原有綁定操作，未接手把時也會看到同一套圖示。

## 1. 初始化時載入 PNG

`Game` 初始化時會呼叫一次 `GamepadIcons::Initialize()`。它讀取 `gamepad_icons.json`，把每個手把按鍵對應到 Solid Duo／Dark theme 的 PNG，再透過 `ResourceManager::LoadTexture()` 載入 14 張貼圖。Dark theme 的圖案是淺色，適合深色 UI。 [圖示設定](../../assets/settings/gamepad_icons.json) · [載入程式](../../Source/UI/Elements/GamepadIcons.cpp)

各畫面共用 `Game` 持有的 `GamepadIcons`。它重用一個 `SpriteUI`，為每張圖設定貼圖、尺寸和中心位置後呼叫 `Draw()`。PNG 的透明區域會沿用既有的 2D 貼圖混合方式處理。 [Game](../../Source/Core/Game.cpp) · [SpriteUI](../../Source/UI/Elements/SpriteUI.cpp)

## 2. HUD 從既有操作綁定取圖示

1. Lucian 的動作控制器照原本的接續條件回傳當下可以提示的動作。`GameScene` 把提示交給 `GameUIManager`，再由 `ActionHintsUI` 繪製。
2. `ActionHintsUI` 用 `GetGamepadHintControl()` 把 `InputAction` 換成圖示。右側四顆鍵取自原有手把綁定，用菱形圖（`Generic_Button_*`）標出按鍵位置，不寫 A／B／X／Y 字樣。GameInput 的 A、B、X、Y 依序是下、右、左、上，所以不管 Xbox 還是 Switch 手把，亮起的位置都正確。迴避的右扳機顯示為 ZR，移動顯示左搖桿。
3. 每一列在最右側留一個圖示位置，動作名稱與長按提示由 `TextRenderer` 畫在圖示左側。文字、圖示和行距一起沿用 HUD 的解析度縮放。

以輕攻擊為例，以前會把「攻撃 A」、H、滑鼠左鍵和手把 X 拼成同一行文字。現在仍由動作規則決定何時顯示「攻撃 A」，右側畫左邊那顆亮起的菱形圖。 [Lucian 提示來源](../../Source/Object/Character/Lucian/Action/LucianAction_Hints.cpp) · [手把提示查詢](../../Source/Input/InputActions.cpp) · [HUD 排版](../../Source/UI/HUD/ActionHintsUI.cpp)

## 3. 選單和拍照模式用提示項目排成一列

暫停底欄原本是一整句翻譯文字，裡面同時寫了動作和按鍵。現在 `PauseMenuView` 按畫面組出各項提示，例如在設定頁用十字鍵上下表示「選擇」、用 L／R 表示「切換分頁」。各項動作名稱從 `ui_text.json` 讀取翻譯。 [選單提示](../../Source/UI/Pause/PauseMenuView.cpp) · [翻譯文字](../../assets/settings/ui_text.json)

`GamepadIcons::DrawPrompts()` 先用 DirectWrite 量文字寬度，加上圖示和間距，再把整列置中。空間不足時，文字、圖示和間距一起縮小。繪製順序是 **底欄色塊 → PNG 圖示 → 文字**。`PauseMenuView` 先送出色塊和圖示，`Game` 隨後呼叫 `DrawText()`，把排隊的文字畫到最上面。 [提示排版](../../Source/UI/Elements/GamepadIcons.cpp) · [文字量測](../../Source/Graphics/Text/TextRenderer.cpp) · [遊戲繪製順序](../../Source/Core/Game.cpp)

勝利確認沿用這個排版函式，顯示下方那顆亮起的菱形圖。讀取失敗時，錯誤文字下一行另外顯示「＋ タイトル画面に戻る」。 [勝利提示](../../Source/UI/HUD/GameUIManager.cpp) · [讀取失敗提示](../../Source/UI/Loading/LoadingScreen.cpp)

## 4. 標題和結果畫面的舊提示已從 PNG 抹掉

這些畫面的舊按鍵文字原本是 PNG 的一部分。2026-11-26 已直接把三張圖從高度 65% 以下塗掉（標題與結果塗黑，標題展示的覆蓋圖改成透明），程式不再裁切。`SceneBase::InitializeBackground()` 依 PNG 原始比例置中顯示，普通標題與結果畫面周圍以黑底填滿，標題展示的下方仍可看見 3D 場景。新提示另外繪製，使用 ＋ 圖示。 [背景配置](../../Source/Scene/SceneBase.cpp) · [標題展示淡入](../../Source/Scene/Scenes/TitleShowcaseScene.cpp) · [結果提示](../../Source/Scene/Scenes/ResultScene.cpp)

V2 舊的 `result_screen.png` 圖檔本身就少了「リザルト画面」最後的「面」。結果畫面改用從 V1 複製的完整素材。 [完整結果圖](../../assets/texture/result_screen_full.png)

標題與結果的置中提示位置可用 `screenPromptTopRatio` 調整，目前從畫面高度的 78% 開始。 [提示位置](../../assets/settings/gamepad_icons.json)

## 5. 標題與暫停選單用文本標記指定圖示

2026-11-30 起，標題、標題展示和暫停選單的提示改由 `ui_text.json` 的文字決定圖示，例如 `"!input(startGame) 開始遊戲"`。標記在哪裡，圖示就畫在哪裡，同一句可放多個；圖示和文字之間的空白照原文。`GamepadIcons::DrawInputPrompts()` 把文字片段和圖示一起量寬，沿用置中與寬度不足時的縮放。只有這個函式解析標記，未知名稱保留原字串並在 Debug 輸出回報一次。 [提示排版](../../Source/UI/Elements/GamepadIcons.cpp) · [選單提示](../../Source/UI/Pause/PauseMenuView.cpp)

名稱來自 `InputActions.cpp` 的 `kMenuBindings`，讀取輸入和提示共用這張表，各列第一個鍵就是提示用的代表鍵：`pause`、`startGame`、`quit`、`menuUp`／`Down`／`Left`／`Right`、`menuConfirm`、`menuBack`、`menuPreviousPage`、`menuNextPage`、`menuResetItem`、`menuResetPage`、`menuToggleHud`。組合名稱 `menuVertical`、`menuHorizontal`、`menuDirections` 由各方向操作的綁定合成（手把畫一張十字鍵圖，鍵盤畫方向鍵）；拍照用的 `cameraMove`（WASD／左搖桿）、`cameraHeight`（Q E／ZL ZR）、`cameraLook`（滑鼠右鍵拖曳／右搖桿）對應自由鏡頭的直寫輸入。某裝置沒有對應圖示時不畫圖。鍵鼠圖示路徑在 `gamepad_icons.json` 的 `keyboardMouseTextures`。 [綁定表](../../Source/Input/InputActions.cpp) · [圖示設定](../../assets/settings/gamepad_icons.json)

顯示哪一套圖示由最近一次有效輸入決定，啟動時預設手把。同一次改動讓 Esc 也綁到 `menuBack`：在設定頁和確認框按 Esc 會回上一頁，不再直接關閉暫停選單；P 和手把 ＋ 仍會直接回到遊戲。 [暫停選單](../../Source/UI/Pause/PauseMenu.cpp)

鍵鼠圖示取自 [Keyboard Mouse Input Icon Pack Free](https://amanz.itch.io/keyboard-mouse-icon-pack-free)（Amanz），使用原始 PNG。授權資訊見素材頁的 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 欄位。

## 疑難排解

| 症狀 | 先看哪裡 |
| --- | --- |
| 啟動時回報某張圖示載入失敗 | 錯誤會列出 `gamepad_icons.json` 的 `textures` 鍵。比對該鍵的完整路徑和素材根目錄。使用 `SSS_ASSET_ROOT` 時也要確認它指到同一套素材。 |
| HUD 的跳躍或攻擊圖示不符 | 先查 `InputActions` 的手把綁定與 `GetGamepadHintControl()` 回傳值，再核對 `gamepad_icons.json` 的 PNG。右側四顆鍵用 `FaceDown`／`FaceRight`／`FaceLeft`／`FaceUp` 表示位置。 |
| 標題或暫停選單的鍵鼠／手把圖示沒切換 | 查 `InputActions::IsGamepadLastUsed()`。手把要按鍵或搖桿越過死區，鍵鼠要按鍵、點擊、滾輪或移動滑鼠；剛連線不會切換。右上角的 HUD 派生提示也會切換（鍵鼠側由 `GetKeyboardMouseHintControl()` 取得，攻擊優先顯示滑鼠鍵）；結果和讀取失敗畫面仍固定手把圖示。 |
| 提示裡出現 `!input(...)` 原字串 | 名稱未知。Debug 輸出會列出 `ui_text.json.texts.<鍵>.<語言>` 與名稱，可用的名稱見第 5 節。 |
| 選單底欄蓋住圖示 | 查 `PauseMenuView::Draw()` 的順序。`DrawPrompts()` 應在 `m_Quads.Draw()` 之後。 |
| 圖示太擠或想調位置 | HUD 查 `action_hints.json` 的 `style`，選單查 `pause_menu.json` 的 `style.footerTextTop`、`style.footerTextHeight`，共用間距查 `gamepad_icons.json` 的 `iconTextGapRatio`、`promptGapRatio`。 |
| 換了主標圖後舊字又露出來 | 新圖也要先把舊提示從 PNG 抹掉，程式不會裁切。 |

## 驗證紀錄

Visual Studio 2026 的 Debug／Release x64 建置成功。兩份建置輸出的 14 張 PNG 和 6 份相關 JSON 均與專案原檔逐位元組相符，也已核對三張背景圖的裁切線。遊戲內排版、淡入效果與 Switch 實體按鍵對應尚未實測。
