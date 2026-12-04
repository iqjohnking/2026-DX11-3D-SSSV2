# 繪製與初始化架構

更新日期：2026-11-20。依本機工作目錄的程式碼整理，包含尚未提交的繪圖層調整。本文說明已查證的呼叫與所有權，不把建置成功當作畫面、音效或效能已驗證。

## 繪製階段

主要順序由 [Game::Draw()](../../Source/Core/Game.cpp) 安排；世界物件由 `ObjectManager` 依 `RenderLayer` 呼叫。

1. `Renderer::BeginFrame()` 準備畫面、Viewport，清除背景與深度。
2. 載入中由 `Renderer::BeginLoadingScreen()` 設定黑色畫面與 UI 狀態，再畫 Loading。
3. 一般場景先由 `PostProcessPipeline::BeginScene()` 準備 HDR 目標，再由 `ShadowMapPass` 產生三層陰影並返回 HDR。
4. `Renderer::BeginOpaque(camera)` 設定不透明階段，繪製 `World3D` 與不透明敵彈。
5. `Renderer::BeginTransparent(camera)` 設定深度唯讀與透明混色，繪製 `WorldTransparent`、透明／加算敵彈與粒子。
6. `PostProcessPipeline::Execute()` 依設定串接 Bloom → Tone Mapping → Color Grading → sRGB 輸出轉換 → FXAA；可關閉的效果會略過。
7. `Renderer::BeginWorldOverlay(camera)` 結合畫面與世界深度，繪製著地圈、二段跳圈等 `WorldOverlay`。
8. `Renderer::BeginUI()` 設定螢幕座標與無深度的 UI，繪製物件與場景 HUD。
9. 提交的遊戲文字、暫停選單及選單文字依原有順序疊上；Debug 再處理 Gizmos 與 ImGui。
10. `Renderer::Present()` 顯示畫面。

不透明世界、場景半透明與粒子在同一套線性 HDR 流程內；World Overlay、HUD、文字與選單在後處理之後。文字經 Direct2D／DirectWrite，第三方工具仍使用自己的繪圖後端。

## GPU 責任與命令入口

| 層 | 責任 | 不由這一層處理的內容 |
| --- | --- | --- |
| `Game`、各 Pass | 決定階段順序、描畫目標與各 Pass 的接續 | 角色動作規則、各物件素材路徑 |
| 遊戲物件 | 準備世界矩陣、外觀、骨骼姿勢、劍軌樣本與可見條件 | 直接取得 DX11 context、上傳頂點或送出原生 `Draw*` |
| `ModelRenderer` | 綁定模型 shader、Toon、dither、Face SDF 與骨骼資料，安排一般、陰影與多姿勢繪製 | 匯入素材、推進動畫或角色狀態 |
| `StaticModel`／`SkinnedModel`、`MeshRenderer` | 保存幾何、材質與 GPU buffer，逐網格設定與繪製；外框沿用相同幾何 | 決定建築陰影要換哪個 shader |
| `SpriteRenderer`、`TrailRenderer` | 擁有動態頂點 buffer，更新資料、綁定資源並提出繪製 | Sprite 動畫播放與劍軌樣本的生命週期 |
| `BulletRenderer`、`PauseMenuRenderer` | 敵彈 Structured Buffer／Instancing；選單色塊的三角形批次 | 敵彈移動、選單操作與頁面狀態 |
| `Renderer` | 擁有 Device、Immediate Context、Swap Chain 與共用狀態，集中原生命令送出 | 依物件類別做一個大型分派 switch |

自製程式直接呼叫 DX11 的 `Draw`、`DrawIndexed`、`DrawInstanced` 只在 [Renderer.cpp](../../Source/Graphics/Device/Renderer.cpp)。各專用 renderer 先設定所需輸入，再呼叫 `Renderer` 的對應入口。集中入口方便設中斷點追蹤，沒有因此增加自動批次、狀態快取、繪製統計或效能保證。第三方程式與 Direct2D 文字不納入這三個原生入口。

建築的 Alpha Cutout 陰影由 `ModelRenderer::DrawShadow(model, shader, world, texture)` 綁定專用 shader 與貼圖，結束後恢復陰影 pass 原有的 Pixel Shader。`StaticModel` 只提供幾何繪製。

劍的多姿勢繪製由 `ModelRenderer::DrawCopies()` 先設定一次 shader、Toon 與 dither，再依姿勢繪製每把劍的本體與外框；`DrawCopiesShadow()` 同樣只準備一次陰影共通狀態。每把仍各自提交模型網格，不是 GPU Instancing。

## 初始化與所有權

`Game` 先建立 DX11 裝置與共用 Pass。場景經 `SceneDefinitionApplier` 依「地形 → 玩家 → 依賴玩家的敵人與 Goal」建立新物件，先套用出生 Transform 與相機互動設定，再呼叫物件的 `Initialize()`，最後套用外觀並登錄到 `ObjectManager`。

| 對象 | 物件／持有者的初始化 | GPU 資源的建立與持有 |
| --- | --- | --- |
| Lucian、敵人 | 讀取 JSON、取得模型與 shader、組裝動畫、碰撞、裝備與特效 | 共享模型持有幾何；各角色的 `SkinningPalette` 持有自己的骨矩陣 buffer |
| 劍、無人機、建築 | 選擇自己的素材、掛接節點、貼圖覆寫及碰撞設定 | 透過 `ResourceManager` 取得唯讀共享資源；裝備仍由角色持有 |
| 程序地形 | 產生 CPU 幾何與個別尺寸，建立材質資料 | `StaticModel::Create()` 委派 `MeshRenderer` 建立 buffer |
| Sprite、HUD、提示圈 | 選圖片與 shader、設定大小、UV 與動畫；`SpriteBase` 呼叫 `SpriteRenderer::Initialize()` | `SpriteRenderer` 持有頂點 buffer 與共享 shader；`SpriteBase` 持有貼圖與播放狀態 |
| 劍軌 | 讀樣式與貼圖，依最大樣本數計算容量，管理軌跡樣本 | `TrailRenderer::Initialize(capacity, shader, error)` 建立並持有動態 buffer |
| 大量敵彈 | `BulletManager` 讀樣式、命中特效，初始化一個 `BulletRenderer` | renderer 持有樣式常數與實例 buffer；不逐發建立 |
| 無人機子彈 | 無人機先產生共用球模型；每發子彈只接收資源、設定位置、速度、壽命與碰撞 | 發射時不建立新的模型 GPU buffer |
| 暫停選單 | `PauseMenu` 讀設定、View 組裝色塊並初始化專用 renderer | `PauseMenuRenderer` 建立 shader、白貼圖與動態頂點 buffer |

`ModelRenderer` 是無自有資源的函式 namespace，不需要 `Initialize()`。`SpriteRenderer` 與 `TrailRenderer` 則有實際持有的 buffer，因此需要初始化；不必為了介面一致替所有繪圖類別新增空函式。

`ResourceManager::Load*()` 會查快取，所以預載與物件初始化都呼叫它，不代表相同檔案讀兩次。共享的模型、貼圖、shader、動畫透過 `shared_ptr<const T>` 提供；Transform、外觀與播放狀態留在各物件。

一般世界物件的 `Initialize()` 以新物件建立一次為前提，不是通用的重設／熱重載 API。例如再次初始化 Lucian 會再加入碰撞體與劍軌。編輯器應沿用既有 setter 或專用重載入口。場景初始化失敗時，由 `SceneManager::FailTransition()` 清除半成品；這不表示每個物件都保證任意重複初始化可回復。

## 解耦合已做到與仍保留的依賴

這次完成的是繪製責任分離，以及自製原生繪製命令的統一送出。遊戲物件不再直接操作 DX11 context，劍軌記錄與 Sprite 動畫也不必自己管理 GPU buffer。

目前仍有這些具體依賴：

- 物件直接呼叫 `ModelRenderer`，`SpriteBase`、`LucianSwordTrail` 直接持有具體 renderer。物件仍需要圖形元件的型別與標頭。
- 圖形元件仍透過 `Renderer::GetInstance()` 取得裝置或 context；資源載入端也使用 `ResourceManager::GetInstance()`。這些全域依賴沒有消除。
- 子彈外觀 `BulletStyleSettings` 與其讀取已移到 `Graphics/Projectiles/`（2026-12-05），`BulletRenderer` 不再引用 Object。`SkinnedModel` 仍引用碰撞幾何中的邊界型別。模組之間尚未做到完全單向依賴。
- 物件仍決定素材與 shader 路徑、讀取自身設定並組裝元件，這符合既有物件／資源層的分工。

因此目前不能描述成「遊戲層與 DX11 完全無關」或「已可直接換圖形後端」。沒有新增可替換後端介面、命令佇列、Render Graph 或全面依賴注入；單人專案先維持足夠清楚的責任界線。

## 已知限制與查證範圍

- 背景預載主要涵蓋角色、裝備、動畫與特效；建築等資源仍可能在主執行緒的場景初始化階段首次載入。沒有量測本機停頓時間。
- 程序地形的棋盤貼圖等資源仍可能逐物件建立，沒有因繪圖層拆分自動加入共用快取。
- Sprite／劍軌接收外部選好的 shader；敵彈／選單 renderer 則載入自己的固定 shader。這是目前的實作分工，尚未統一成單一初始化介面。
- 本文對照原始碼與資料；最近一次收尾修改完成 VS 2026 Debug／x64 建置。畫面一致性、實際效能與載入體感仍未在本次文件整理中執行驗證。

主要實作：[ModelRenderer](../../Source/Graphics/Model/ModelRenderer.cpp)、[SpriteRenderer](../../Source/Graphics/Sprites/SpriteRenderer.cpp)、[TrailRenderer](../../Source/Graphics/Effects/TrailRenderer.cpp)、[BulletRenderer](../../Source/Graphics/Projectiles/BulletRenderer.cpp)、[PauseMenuRenderer](../../Source/Graphics/UI/PauseMenuRenderer.cpp)、[SceneDefinitionApplier](../../Source/Scene/Definition/SceneDefinitionApplier.cpp)、[ResourceManager](../../Source/Resource/ResourceManager.cpp)。
