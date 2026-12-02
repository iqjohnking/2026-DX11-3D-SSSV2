# 第 11 章　模型、資源與共用繪製元件

資源經 `AssetPath` 解析路徑、`ResourceManager` 查快取，沒有才載入。模型、貼圖、Shader、動畫以唯讀共享的方式交給物件；位置、外觀與動畫播放狀態由各物件自己保存。

2026-11-20 核對資源與物件初始化的分工：物件仍選擇自己的模型、shader 與貼圖，並組裝動畫、碰撞、裝備；GPU 資源由圖形類別建立。這是責任分離，尚未移除具體型別與單例依賴，詳見 [繪製與初始化架構](../rendering.md)。

## 11.1 模型、骨架與貼圖匯入

靜態模型（建築、劍、無人機）與骨骼模型（Lucian、敵人）都用 Assimp 匯入。貼圖可以是外部檔案或嵌在模型檔內。色彩貼圖與數值貼圖（例如 Face SDF）用不同格式載入。

- **使用技巧**：Assimp 匯入時轉左手座標、三角化、補法線與切線；靜態模型把節點變換烘進頂點；骨骼模型保留節點階層、**骨骼（Bone）** Offset 矩陣與頂點權重；動畫通道用骨骼名稱對應到骨架；色彩貼圖用 sRGB 格式（取樣時自動轉 Linear），數值貼圖用 UNORM 保留原值。
- **限制**：只讀基礎色貼圖，沒有法線貼圖等 PBR 通道。沒有骨架重定向。
- **實作**：[AssimpModelLoader.cpp](../../../Source/Graphics/Import/AssimpModelLoader.cpp)、[AnimationLoader.cpp](../../../Source/Graphics/Import/AnimationLoader.cpp)、[AssimpConverter.cpp](../../../Source/Graphics/Import/AssimpConverter.cpp)、[Texture.cpp](../../../Source/Graphics/Material/Texture.cpp)

## 11.2 資源快取與非同步預載

同一個檔案只載入一次，之後共用。進入關卡前在背景執行緒預先載入資源，期間顯示 Loading 畫面。

- **使用技巧**：資源快取（以正規化路徑加上用途當 key，回傳 `shared_ptr`）；`std::async` 背景載入；**DX11 Deferred Context**——背景執行緒把貼圖上傳記錄成 Command List，由主執行緒的 Immediate Context 執行；取消用 atomic flag 通知。
- **限制**：同時只能有一個預載工作。世界物件仍由主執行緒建立，預載並未涵蓋所有資源；建築仍可能在正式初始化時首次載入。沒有通用的資源熱重載，也沒有依記憶體壓力自動釋放。
- **實作**：[ResourceManager.cpp](../../../Source/Resource/ResourceManager.cpp)、[ResourceManager.h](../../../Source/Resource/ResourceManager.h)

## 11.3 路徑解析與 JSON 讀寫

素材路徑以執行檔的位置為基準，開發時也可以用 `SSS_ASSET_ROOT` 指定 `assets/` 的位置。設定檔的驗證、錯誤訊息、儲存與重讀見[第 13 章](13_settings_data.md)。

- **實作**：[AssetPath.cpp](../../../Source/File/AssetPath.cpp)

## 11.4 程序幾何、Sprite 與文字

地面、平台、圓柱與斜坡的網格在執行時生成。除了用格紋顯示尺寸，也支援[貼圖圖集平台](06_rendering.md#platform-atlas)與[純碰撞平台](08_collision_terrain.md#89-純碰撞平台)。2D 圖片支援序列圖動畫與 Billboard。Loading 使用[專用遮罩 Shader](09_scene_flow.md#91-場景切換與-loading)。文字支援中日文，也可指定粗細、對齊與陰影。

- **使用技巧**：程序生成網格（Procedural Mesh），尺寸改變時模型與碰撞體一起更新；Sprite Sheet 動畫；DirectWrite 排版 + Direct2D 繪製，字型隨遊戲附帶（Noto Sans JP、MelodyLine）。
- **分工**：`SpriteBase` 管理圖片、UV、大小與動畫，`SpriteRenderer` 持有並更新頂點 buffer。`ModelRenderer` 不持有 GPU 資源，因此沒有初始化函式；模型 buffer 由模型與 `MeshRenderer` 持有。
- **限制**：逐字顯示（打字機效果）的 API 已寫好但沒有使用端，遊戲沒有對話系統。
- **實作**：[StagePlatform.cpp](../../../Source/Object/Terrain/StagePlatform.cpp)、[Animation2D.cpp](../../../Source/Object/Sprite/Animation2D.cpp)、[SpriteBillboard.cpp](../../../Source/Object/Sprite/SpriteBillboard.cpp)、[SpriteRenderer.cpp](../../../Source/Graphics/Sprites/SpriteRenderer.cpp)、[TextRenderer.cpp](../../../Source/Graphics/Text/TextRenderer.cpp)

## 11.5 敵方子彈的批次繪製

畫面上大量的敵方子彈一次畫完，外觀是發光的球。

- **使用技巧**：**GPU Instancing**——每顆子彈的位置、半徑、樣式編號寫進 Structured Buffer，一次 Draw Call 畫出所有相同混合模式的子彈；**Impostor**——每顆子彈其實是一片面向鏡頭的四邊形，Pixel Shader 裁成圓形並重建半球法線，再加上 Fresnel 邊緣光、流動的分形雜訊、假光源明暗與高光，看起來像立體的球；半透明樣式由遠到近排序後才提交。
- **設定**：`defaults`、`styles`（`bullet_styles.json`）。[第 13 章](13_settings_data.md)
- **限制**：假光照不讀場景的方向光。無人機的子彈走一般模型繪製，不是這一套。
- **實作**：[BulletRenderer.cpp](../../../Source/Graphics/Projectiles/BulletRenderer.cpp)、[BulletOrbPS.hlsl](../../../shader/BulletOrbPS.hlsl)

## 11.6 共用程式碼實作索引

| 項目 | 實作 |
| --- | --- |
| 頂點格式 | [Vertex3D.h](../../../Source/Graphics/Model/Vertex3D.h) · [SkinnedVertex3D.h](../../../Source/Graphics/Model/SkinnedVertex3D.h) |
| CPU 與 Shader 的綁定槽位及共用宣告 | [ShaderSlots.h](../../../Source/Graphics/Material/ShaderSlots.h) · [common.hlsl](../../../shader/common.hlsl) |
| 骨骼數量上限與蒙皮矩陣表 | [SkinningConstants.h](../../../Source/Graphics/Animation/SkinningConstants.h) · [SkinningConstants.hlsli](../../../shader/SkinningConstants.hlsli) · [SkinningPalette.cpp](../../../Source/Graphics/Animation/SkinningPalette.cpp) |
| 有限值與數值範圍的共用檢查 | [MathUtil.h](../../../Source/Math/MathUtil.h) |
| INI 讀取工具 | [IniFile.cpp](../../../Source/File/IniFile.cpp)。目前遊戲設定使用 JSON。 |
| 設定檔的讀取與資料結構 | [第 13 章](13_settings_data.md) |
