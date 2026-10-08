# 2026-DX11-3D-SSSV2

獨立的 DX11 專案，使用 Visual Studio 2026、v145、Windows SDK 與 C++20。

## 程式流程

`main.cpp` → `Application::Run()` → `Game::Update()`／`Game::Draw()`。
更新順序集中在 `Game::Update()`：

`InputManager` → 套用場景切換 → 加入待新增物件 → SceneBase 邏輯 → GameObjectCollection 更新物件 → CollisionSystem 判定／通知 → 釋放待刪除物件 → ImGui 每幀準備。

繪製順序為 Renderer 準備畫面 → SceneBase → 場景物件 → DebugManager／ImGui → Present。

| 檔案 | 責任 |
|---|---|
| `src/main.cpp` | Windows 入口，建立 App 並呼叫 Run |
| `src/Application.h`、`src/Application.cpp` | 視窗、DPI、模式切換、IME、Windows 訊息、主迴圈及關閉確認 |
| `src/Game.h`、`src/Game.cpp` | 遊戲更新與繪製順序、CPU 耗時計量及資源生命週期 |
| `src/Renderer.h`、`src/Renderer.cpp` | 高效能 GPU 選擇、DX11 裝置、交換鏈、畫面目標與 Present |
| `src/DebugManager.h`、`src/DebugManager.cpp` | ImGui、效能顯示與顯示設定 |
| `src/JsonFile.h`、`src/JsonFile.cpp` | UTF-8 JSON 讀寫，寫完暫存檔再取代目標 |
| `src/InputManager.h`、`src/InputManager.cpp` | Microsoft GameInput，鍵盤、滑鼠與各個控制器的每幀狀態 |
| `src/SceneManager.h`、`src/SceneManager.cpp` | 擁有當前 SceneBase，下一幀開始時套用場景切換 |
| `src/SceneBase.h` | 抽象場景基底，持有場景內 GameObjectCollection／CollisionSystem |
| `src/SceneName.h` | TITLE／GAME／RESULT 識別子與顯示名稱 |
| `src/TitleScene.h`、`src/GameScene.h`、`src/ResultScene.h` | 三個具體場景，目前保留空內容 |
| `src/GameObjectBase.h` | 物件更新、繪製、碰撞通知，持有世界座標 Collider |
| `src/GameObjectCollection.h`、`src/GameObjectCollection.cpp` | 場景物件的唯一所有權、延後新增／刪除與走訪 |
| `src/CollisionSystem.h`、`src/CollisionSystem.cpp` | 收集本場景 Collider，重疊判定、通知與查詢 |
| `src/Collider.h`、`src/Collider.cpp` | 形狀、用途、啟用狀態與形狀組合分派 |
| `src/CollisionGeometry.h`、`src/CollisionGeometry.cpp` | 從原專案移植的幾何資料、判定、接觸與 Sweep 計算 |

Game、Renderer、DebugManager、InputManager、SceneManager 使用 `std::shared_ptr<T> GetInstance()`，每次取得同一個實例。
GameObjectCollection 與 CollisionSystem 是 **SceneBase 的成員**，各場景各有自己的實例，不共用全域物件清單。
共同基底一律以 `Base` 結尾並設為抽象類別。SceneBase 與 GameObjectBase 使用純虛擬解構函式，保留可共用的預設行為；只建立具體派生類別。
Shutdown 先釋放場景，再釋放 ImGui、GameInput 與 DX11 資源。JsonFile 是不持有狀態的檔案函式，不是 Manager。

## 輸入與場景物件

InputManager 使用官方 `Microsoft.GameInput` **3.5.283／v3 API**，每幀輪詢。
鍵盤與滑鼠各建立一個 aggregate device，合併同種類裝置；控制器則各自保存連線期間固定的 Id。
`IsKeyDown/Pressed/Released`、`IsMouseButtonDown/Pressed/Released` 提供按住／本幀按下／本幀放開。
`GetMouse()` 提供移動與滾輪差值；`GetControllers()` 提供各裝置的手把按鈕、類比搖桿、扳機，以及一般控制器的軸、按鈕和方向開關。
裝置插拔通知會先排入佇列，下一次 Update 才更動清單。回傳的狀態參照只供目前這一幀使用。
失去前景或顯示關閉確認時清空輸入，回到前景時不把原本按住的鍵當成新按下。F3／F11 也讀取同一套輸入。
每幀輪詢可能漏掉兩幀間完整完成的極短按下／放開；目前沒有另建輸入事件歷史或動作映射系統。

`SceneManager::ChangeScene(std::make_unique<YourScene>())` 於下一幀開始套用，避免在物件回呼中銷毀正在使用的 SceneBase。
啟動進入 `TitleScene`。鍵盤上排的 **0** 每次按下，依 `TITLE → GAME → RESULT → TITLE` 循環；長按不連續切換。
快捷鍵由 Game 讀取 InputManager 狀態，SceneManager 建立新的具體場景，下一幀開始時安全套用。
現有效能面板顯示目前場景名稱，可按 F3 顯示。三個場景目前沒有遊戲物件，舊角色、關卡與素材仍未移植。
場景透過 `GetGameObjectCollection().Add(std::unique_ptr<GameObjectBase>)` 接受物件所有權，新物件於下一幀開始加入。
`Remove(object)` 先標記並停用物件，更新／碰撞或繪製走訪結束後才釋放；重複要求移除不會重複刪除。
物件死亡、場景切換後，先前取得的物件指標不可再使用。

物件透過 `GetColliders()` 持有及更新世界座標形狀；CollisionSystem 每幀建立快照，跳過停用 Collider、停用物件及同一物件內的碰撞體。
發生重疊時呼叫物件的 `OnCollision`，預設每幀通知。物件在通知中要求移除或停用後，當幀不再收到後續通知。
`Overlap(collider, ignored)` 回傳重疊物件，對同一物件去重；判定不會自動推擠、套用重力或扣血。

## 碰撞形狀與範圍

保留原專案的 Segment、Plane、Sphere、Capsule、直立 Cylinder、AABB、OBB，並把原本另外處理的 Ramp 和地面 Quad 納入同一個 Collider 入口。
`SetAABB`、`SetOBB`、`SetRamp` 建立世界座標形狀；角度沿用原專案的弧度。

支援的配對（反向順序同樣支援）：

| 形狀 | 對應形狀 |
|---|---|
| Segment | Plane、Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Plane | Sphere、Capsule、AABB、OBB |
| Sphere | Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Capsule | Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Cylinder | Cylinder |
| AABB | AABB |
| OBB | OBB |

形狀種類全部保留，但原專案沒有提供任意兩種形狀之間的完整矩陣，例如 Cylinder–OBB、AABB–OBB、Ramp–Ramp 仍未實作。
可用 `IsCollisionSupported` 區別未支援配對；未支援配對的 `CheckCollision` 回傳 false。
Capsule–盒體／Cylinder 與 Sweep 沿用原專案的近似算法，不是完整剛體物理或精確連續碰撞系統。

## 已接入功能

- 啟動為 **1280×720 視窗**；F11 切換 **1920×1080 無邊框模式**，再按返回原位置。
- 兩種模式皆為 16:9；禁止拉伸及最大化，DPI 改變時仍維持指定的客戶區像素大小。
- 無邊框模式定位到目前螢幕左上角。本階段固定為 1920×1080，適用目前的 1080p 螢幕；不自動改成其他螢幕解析度。
- back buffer 與客戶區大小相同；內部渲染解析度獨立設定尚未加入。
- 停用遊戲視窗的 IME，並停用 ImGui 的 IME 回呼；目前沒有文字輸入元件。
- 關閉視窗或 Alt+F4 顯示確認對話，預設選擇「否」，取消後繼續遊戲。
- 效能面板預設顯示，**F3** 切換：FPS、幀時間、CPU 更新／繪製時間、Present／垂直同步時間、解析度及實際 GPU 名稱。
- FPS 每 0.5 秒更新；其餘顯示上一幀數值。CPU render 包含 ImGui 提交，Present 另計；這些不是 GPU 執行時間。
- 高性能順序選取支援 DX11 的硬體 GPU，並加入 NVIDIA／AMD 提示匯出。可在效能面板確認實際裝置。
- ImGui Win32／DX11 backend 已接上初始化、每幀更新、Windows 訊息、繪製及關閉流程。
- nlohmann JSON 已接上實際讀寫：效能面板顯示設定儲存在 **執行檔旁的 `config/debug.json`**，不受工作目錄影響。

首次正常結束會建立設定檔，例如：

```json
{
    "showPerformance": true
}
```

設定格式錯誤時採用預設值，保留原檔；存檔失敗會送出偵錯訊息。
其他程式碼可直接呼叫 `JsonFile::Load(path)`／`JsonFile::Save(path, value)`；失敗以例外通知呼叫者。

## 第三方程式碼與註解

ImGui 1.91.0 WIP 與 nlohmann JSON 3.11.3 沿用原專案版本，複製到 `third_party`，不依賴原專案路徑。
自製 `.cpp`／`.h` 註解皆使用日文，檔案為 UTF-8 BOM、CRLF。
第三方原有註解及授權保持保留。碰撞幾何需要的 DirectXTK SimpleMath 檔案放在 `third_party/DirectXTK`；僅替換 SimpleMath.cpp 的 Toolkit PCH 引入，以便獨立編譯，不引入整套 Toolkit。

GameInput 版本記錄在 `packages.config`，套件位於 `packages/Microsoft.GameInput.3.5.283`，由官方 NuGet targets 設定 include 與 library。
來源：[Microsoft GameInput 套件](https://www.nuget.org/packages/Microsoft.GameInput/3.5.283)、[微軟輸入 API 概要](https://learn.microsoft.com/ja-jp/gaming/gdk/docs/features/common/input/overviews/input-overview?view=gdk-2604)、[DirectXTK SimpleMath](https://github.com/microsoft/DirectXTK)。
在套件未還原的電腦，先使用 Visual Studio 的 NuGet 套件還原。
執行需要支援 v3 API 的 GameInput Runtime；本機目前安裝 3.1。新電腦可使用官方套件內的 `redist/GameInputRedist.msi` 安裝；本次未變更系統 Runtime。

## Assimp

沿用原專案使用的 Assimp **5.2.5**，標頭、x64 Debug／Release import library 及 DLL 放在 `third_party/assimp/5.2.5`。
專案以相對路徑設定 include 與 library；Debug 連結 `assimp-vc143-mtd.lib`，Release 連結 `assimp-vc143-mt.lib`。
建置後 `CopyAssimpRuntime` 將對應 DLL 複製到執行檔旁，不依賴本機 `C:\assimp` 安裝位置。
Visual Studio 的 `third_party\assimp` filter 收納標頭、函式庫、DLL 與授權檔。

可直接 `#include <assimp/Importer.hpp>`，以 `Assimp::Importer::ReadFile()` 匯入模型；回傳的 `aiScene` 由 Importer 持有，Importer 銷毀或重新讀檔後不可繼續使用。
原專案的 `AssimpPerse` 是依賴 Mesh／Material／Texture 的自製封裝，本次未移植。模型 GPU 上傳、材質／貼圖轉換、動畫及繪製仍未接入。
來源與授權：[Assimp 5.2.5](https://github.com/assimp/assimp/tree/v5.2.5)、[LICENSE](https://github.com/assimp/assimp/blob/v5.2.5/LICENSE)。

2026-10-08：Debug／x64 專案建置成功，0 警告、0 錯誤；Assimp 的 Debug／Release 標頭編譯及連結檢查通過，Debug DLL 複製內容一致。
記錄為 `build/Assimp-Debug-x64.log` 與 `build/AssimpLinkCheck.log`。檢查未加入專案，也未執行模型讀取或啟動遊戲。

## 仍未移植

Alt+Enter 獨占全螢幕、自訂 CPU 限幀／timeBeginPeriod、IME 開關、舊遊戲場景／素材、DirectXTK 的渲染／音效等其他功能與舊模型載入封裝。
main 的主控台 UTF-8 設定、CRT 記憶體報告及集中引入標頭也未加入。

## 建置與檢查

用 Visual Studio 2026 開啟 `2026-DX11-3D-SSSV2.slnx`，選擇 Debug／x64。
輸出位於 `bin/x64/Debug/2026-DX11-3D-SSSV2.exe`。

2026-10-08：三個 Manager 與場景所有權整合後，Debug／x64 建置成功，0 警告、0 錯誤。
建置記錄：`build/Managers-Debug-x64.log`。
未開遊戲視窗的檢查通過：51 個支援方向配對的重疊／反向對稱、球體分離、Collider 停用、Quad 穿越、物件延後增刪、碰撞通知中刪除／修改形狀、場景延後切換，以及手把／一般控制器按鈕狀態轉換。
檢查入口未加入專案；GameInput 的真實裝置、插拔、焦點切換、F11、IME、確認對話與效能介面仍未做實際遊戲操作確認。
