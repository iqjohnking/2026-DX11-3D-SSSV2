# 操作提示改用手把圖示

紀錄日期為 2026-11-26。這一版固定用白色 Switch 手把圖示呈現操作提示。鍵盤和滑鼠仍照原有綁定操作，未接手把時也會看到同一套圖示。

## 1. 初始化時載入 PNG

`Game` 初始化時會呼叫一次 `GamepadIcons::Initialize()`。它讀取 `gamepad_icons.json`，把每個手把按鍵對應到 Solid Duo／Dark theme 的 PNG，再透過 `ResourceManager::LoadTexture()` 載入 14 張貼圖。Dark theme 的圖案是淺色，適合深色 UI。 [圖示設定](../../assets/settings/gamepad_icons.json) · [載入程式](../../Source/UI/Elements/GamepadIcons.cpp)

各畫面共用 `Game` 持有的 `GamepadIcons`。它重用一個 `SpriteUI`，為每張圖設定貼圖、尺寸和中心位置後呼叫 `Draw()`。PNG 的透明區域會沿用既有的 2D 貼圖混合方式處理。 [Game](../../Source/Core/Game.cpp) · [SpriteUI](../../Source/UI/Elements/SpriteUI.cpp)

## 2. HUD 從既有操作綁定取圖示

1. Lucian 的動作控制器照原本的接續條件回傳當下可以提示的動作。`GameScene` 把提示交給 `GameUIManager`，再由 `ActionHintsUI` 繪製。
2. `ActionHintsUI` 用 `GetGamepadHintControl()` 把 `InputAction` 換成圖示。A、X、Y 取自原有手把綁定，迴避的右扳機顯示為 ZR，移動顯示左搖桿。
3. 每一列在最右側留一個圖示位置，動作名稱與長按提示由 `TextRenderer` 畫在圖示左側。文字、圖示和行距一起沿用 HUD 的解析度縮放。

以輕攻擊為例，以前會把「攻撃 A」、H、滑鼠左鍵和手把 X 拼成同一行文字。現在仍由動作規則決定何時顯示「攻撃 A」，右側直接畫 X 鍵的 PNG。 [Lucian 提示來源](../../Source/Object/Character/Lucian/Action/LucianAction_Hints.cpp) · [手把提示查詢](../../Source/Input/InputActions.cpp) · [HUD 排版](../../Source/UI/HUD/ActionHintsUI.cpp)

## 3. 選單和拍照模式用提示項目排成一列

暫停底欄原本是一整句翻譯文字，裡面同時寫了動作和按鍵。現在 `PauseMenuView` 按畫面組出各項提示，例如在設定頁用十字鍵上下表示「選擇」、用 L／R 表示「切換分頁」。各項動作名稱從 `ui_text.json` 讀取翻譯。 [選單提示](../../Source/UI/Pause/PauseMenuView.cpp) · [翻譯文字](../../assets/settings/ui_text.json)

`GamepadIcons::DrawPrompts()` 先用 DirectWrite 量文字寬度，加上圖示和間距，再把整列置中。空間不足時，文字、圖示和間距一起縮小。繪製順序是 **底欄色塊 → PNG 圖示 → 文字**。`PauseMenuView` 先送出色塊和圖示，`Game` 隨後呼叫 `DrawText()`，把排隊的文字畫到最上面。 [提示排版](../../Source/UI/Elements/GamepadIcons.cpp) · [文字量測](../../Source/Graphics/Text/TextRenderer.cpp) · [遊戲繪製順序](../../Source/Core/Game.cpp)

勝利確認沿用這個排版函式顯示 A。讀取失敗時顯示 ＋，供玩家返回標題。 [勝利提示](../../Source/UI/HUD/GameUIManager.cpp) · [讀取失敗提示](../../Source/UI/Loading/LoadingScreen.cpp)

## 4. 標題和結果畫面在繪製時裁掉舊提示

這些畫面的舊按鍵文字是原始 PNG 的一部分。`SceneBase::InitializeBackground()` 先依 PNG 原始比例算出置中的顯示範圍，再用 `SetUV()` 保留上方主標，並以同一比例縮短 `SpriteUI` 的高度。普通標題與結果畫面以黑底填滿，標題展示的下方仍可看見 3D 場景。新提示另外繪製，使用 ＋ 圖示。原始 PNG 保留在素材目錄。 [背景裁切](../../Source/Scene/SceneBase.cpp) · [標題展示淡入](../../Source/Scene/Scenes/TitleShowcaseScene.cpp) · [結果提示](../../Source/Scene/Scenes/ResultScene.cpp)

| 畫面 | 參數 | 從上方保留的高度 |
| --- | --- | --- |
| 標題 | `titleArtworkHeightRatio` | 65% |
| 標題展示 | `overlayArtworkHeightRatio` | 65% |
| 結果 | `resultArtworkHeightRatio` | 65% |

V2 舊的 `result_screen.png` 圖檔本身就少了「リザルト画面」最後的「面」。結果畫面改用從 V1 原樣複製的完整素材。 [完整結果圖](../../assets/texture/result_screen_full.png)

換主標圖時，依新圖裡主標和舊提示的位置調整裁切比例。標題與結果的置中提示位置可用 `screenPromptTopRatio` 調整，目前從畫面高度的 78% 開始。 [標題與結果配置](../../assets/settings/scene_flow.json) · [標題展示配置](../../assets/settings/title_showcase_settings.json) · [提示位置](../../assets/settings/gamepad_icons.json)

## 疑難排解

| 症狀 | 先看哪裡 |
| --- | --- |
| 啟動時回報某張圖示載入失敗 | 錯誤會列出 `gamepad_icons.json` 的 `textures` 鍵。比對 `textureDirectory`、PNG 檔名和素材根目錄。使用 `SSS_ASSET_ROOT` 時也要確認它指到同一套素材。 |
| HUD 的跳躍或攻擊圖示不符 | 先查 `InputActions` 的手把綁定與 `GetGamepadHintControl()` 回傳值，再核對 `gamepad_icons.json` 的 PNG。實體手把的 A／B、X／Y 需在遊戲內驗證。 |
| 用鍵鼠時仍顯示手把按鍵 | 這是目前固定手把圖示的設計。鍵鼠實際操作可查 `InputActions.cpp`。 |
| 選單底欄蓋住圖示 | 查 `PauseMenuView::Draw()` 的順序。`DrawPrompts()` 應在 `m_Quads.Draw()` 之後。 |
| 圖示太擠或想調位置 | HUD 查 `action_hints.json` 的 `style`，選單查 `pause_menu.json` 的 `style.footerTextTop`、`style.footerTextHeight`，共用間距查 `gamepad_icons.json` 的 `iconTextGapRatio`、`promptGapRatio`。 |
| 主標被切到或舊字還露出來 | 先直接開啟 PNG 確認主標完整，再查上表的裁切比例。裁切線應落在主標下緣與舊提示上緣之間。 |

## 驗證紀錄

Visual Studio 2026 的 Debug／Release x64 建置成功。兩份建置輸出的 14 張 PNG 和 6 份相關 JSON 均與專案原檔逐位元組相符，也已核對三張背景圖的裁切線。遊戲內排版、淡入效果與 Switch 實體按鍵對應尚未實測。
