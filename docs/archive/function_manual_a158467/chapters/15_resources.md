# 第 15 章　模型、資源與共用繪製能力

本章涵蓋 F252 至 F264。資源通常經 `AssetPath` 解析路徑，由 `ResourceManager` 查快取，再交給匯入器、Texture 或 Shader 建立資料。載入完成的模型、貼圖、Shader 與 Clip 以唯讀共享參照交給物件，Transform、外觀及動畫播放狀態仍由各物件持有。

這一章同時收錄遊戲已使用的底層能力與尚未找到實際使用端的共用 API。尤其 F260 的 INI 讀取、F263 的部分文字與局部格式，不能直接解讀成已完成一套遊戲設定或對話系統。F264 是原清單的合併索引，涵蓋球形敵彈的批次描畫與材質算法，傷害、彈幕及壽命管理另見第 05、10 章。

本快照另包含 DDS 檔案／記憶體貼圖載入及 Checkerboard 程序貼圖，分別放在 F254、F261 一併說明，避免漏掉原清單未展開的資源能力。只確認原始碼與呼叫關係，沒有宣稱所有素材或硬體路徑都已實機測試。

### F252 Assimp 靜態模型匯入

**實作狀態** 遊戲已接入。

**用途與流程** `ResourceManager::LoadModel()` 解析模型路徑後呼叫 `AssimpModelLoader::Load()`，要求左手座標、三角化、補平滑法線及切線，並開啟節點 Transform 烘焙。匯入器逐一複製 Mesh、索引及材質資料，確認頂點索引合法，再由 StaticModel 建立 GPU Mesh、材質常數與局部 Bounds，供建築及裝備等物件共用。

**設定與界線** 模型路徑由物件種類或素材契約指定。非三角面、沒有位置或無有效索引的 Mesh 會按對應規則略過或失敗，警告可回報。此路徑把節點姿勢烘到頂點，不保留可播放的節點動畫，骨骼動畫改走 F253。

**主要實作** [靜態模型載入與轉換](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AssimpModelLoader.cpp#L17)

### F253 骨骼模型、骨架與動畫匯入

**實作狀態** 遊戲已接入。

**用途與流程** `AnimationLoader::LoadModel()` 建立節點父子關係、骨骼 Offset、頂點權重與材質，SkinnedModel 再建立 GPU 幾何並保留原始 Mesh。`LoadClip()` 選取指定 Animation Stack，將 Position、Rotation、Scale Key 依名稱對應到模型 Skeleton 的節點。ResourceManager 以模型、動畫檔與 Stack 組合快取，避免錯用不同骨架的通道索引。

**設定與界線** 各角色動畫資料檔指定素材，蒙皮骨骼容量由共用常數定義。無對應節點的動畫通道會略過，完全無可用通道則失敗。盤點修正　名稱對應並未提供任意骨架的自動 Retarget，換角色仍需核對階層、軸向、Bind Pose 與權重。

**主要實作** [骨骼模型載入](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AnimationLoader.cpp#L130) 與 [Clip 通道對應](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AnimationLoader.cpp#L262)

### F254 材質、外部與內嵌貼圖

**實作狀態** 遊戲已接入，共用載入器支援多種來源。

**用途與流程** `AssimpConverter` 複製材質色、Emission 等資料，將 Diffuse 第一槽轉成 TextureSource。外部圖片保留子目錄，失效的作者絕對路徑可退回同包同名圖片；內嵌來源會複製壓縮圖片 bytes，或將 BGRA Texel 轉 RGBA，避免依賴已銷毀的 Importer。Texture 支援檔案、記憶體圖片及原始像素，另可走 DDS 載入。

**設定與界線** 圖片失敗時，模型可保留材質色並回報警告；幾何或骨架錯誤仍會失敗。讀取到 Specular 等值不表示 Toon Shader 會完整使用所有材質屬性，目前貼圖轉換主要處理 Diffuse 首槽，沒有完整 PBR 通道匯入。

**主要實作** [內嵌及外部貼圖轉換](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Import/AssimpConverter.cpp#L111)

### F255 色彩貼圖與原始數值取樣

**實作狀態** 遊戲已接入。

**用途與流程** Texture 建立時接受 `TextureSamplingMode`，色彩貼圖使用 sRGB 格式，讓 GPU 取樣時轉成 Linear；Face SDF 等數值資料使用 Raw UNORM，保留通道數值。ResourceManager 的貼圖快取 Key 包含模式，同一檔案以兩種用途載入時不會誤共用錯誤格式。DDS 路徑也依模式選擇對應載入旗標。

**設定與界線** 模式由呼叫端傳入，預設是 ColorSRGB。它不會自動判斷檔名或圖片內容，也不負責校正來源圖片本身的製作色域。使用 SDF、Mask 或其他資料圖時，應明確確認 Raw 參數；否則數值轉換會改變門檻判斷。

**主要實作** [快取依取樣模式區分](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Resource/ResourceManager.cpp#L25) 與 [GPU 格式選擇](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/Texture.cpp#L29)

### F256 資源快取與共享

**實作狀態** 遊戲已接入。

**用途與流程** ResourceManager 為貼圖、Shader、靜態模型、骨骼模型、Clip 及音效資料各維護快取。每次要求先解析正規化路徑並查 Key，存在就回傳同一資源，缺少才建立；載入失敗不新增成功項目。Shader Key 包含 Shader 路徑、蒙皮型別及 Geometry Shader，Clip Key 包含模型與 Stack。

**設定與界線** 模型、圖片、Shader 與 Clip 對外提供唯讀 shared_ptr，角色各自保存播放與外觀狀態。快取由明確 Shutdown 清空，仍被使用端持有的共享資源不會立刻失效。沒有看到基於記憶體壓力或距離的自動淘汰，也不會因為磁碟檔案改動就自動熱更新。

**主要實作** [資源快取與型別介面](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Resource/ResourceManager.h#L23)

### F257 非同步預載、完成與取消

**實作狀態** 遊戲已接入。

**用途與流程** `BeginPreload()` 建立 DX11 Deferred Context，以 `std::async` 啟動單一背景工作。`Texture::ScopedUploadContext` 讓該執行緒的圖片上傳與 Mip 生成記錄到 Deferred Context，工作結束產生 Command List。主執行緒 `FinishPreload()` 取得結果，透過 Immediate Context 執行該清單，才讓場景完成初始化。

**設定與界線** 同時只接受一個預載，取消以 atomic flag 通知，隨後仍收回 future 並處理已排入的上傳。盤點修正　背景工作可做 CPU 匯入及必要資源建立，並非整套 Game 或所有 GPU 呼叫平行執行；使用者操作期間仍由主執行緒安排世界建立與繪製。

**主要實作** [背景工作與 Deferred Context](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Resource/ResourceManager.cpp#L274)

### F258 素材根目錄與路徑解析

**實作狀態** 遊戲已接入。

**用途與流程** `AssetPath::Resolve()` 接受 UTF-8 路徑，將相對路徑接到執行檔目錄。若第一段是 assets，會檢查 `SSS_ASSET_ROOT`，有設定時改接指定素材根目錄；沒有設定就使用 exe 旁的 assets。最後轉成正規化的絕對 UTF-8 路徑，讓執行時工作目錄改變也不影響素材定位。

**設定與界線** `SSS_ASSET_ROOT` 必須是絕對路徑，空路徑、環境變數過長與檔案系統例外會回傳錯誤。Shader 及 config 仍依執行檔位置處理。盤點修正　部分舊架構文字提到 ResourceManager::ResolvePath，本快照實際共用解析入口已是 AssetPath。

**主要實作** [路徑與素材根目錄規則](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/AssetPath.cpp#L18)

### F259 JSON 格式、鍵名與數值驗證

**實作狀態** 遊戲已接入，共用能力由各 Loader 採用。

**用途與流程** `JsonData` 提供格式版本、物件型別、必要鍵、未知鍵、整數／布林／字串／向量及有限數值的檢查。`Fail()` 將檔案與鍵路徑加入錯誤，讓 Loader 能指出哪一項不合法。各資料 Loader 再加上自己特有的條件，例如起訖順序、範圍或跨資料的一致性，驗證通過後才交給使用端。

**設定與界線** 驗證規則由 C++ Loader 定義，JSON 的 formatVersion 決定可接受格式。它沒有獨立 JSON Schema 自動推導系統，也不能保證所有 Loader 對未知鍵的策略完全相同。錯誤發生後如何保留舊值、停止建物件或以中性值繼續，仍由各功能擁有者決定。

**主要實作** [共用 JSON 鍵與型別檢查](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/JsonData.cpp#L101)

### F260 JSON 安全寫入與 INI 唯讀工具

**實作狀態** JSON 遊戲及工具已使用，INI 僅確認共用能力。

**用途與流程** `JsonFile::Save()` 先把文件完整序列化，再寫入帶 Process ID 的暫存檔；關閉成功後，以 Windows Replace 及 Write Through 旗標取代原檔。失敗時清理暫存檔並拋出例外。另一組 `IniFile` 提供字串、整數、浮點與布林唯讀查詢，缺值或解析失敗可回傳指定預設值。

**設定與界線** JSON 被偏好與作者工具保存流程使用，保留鍵順序的版本可支援易讀輸出。盤點修正　全域搜尋未找到 IniFile 在工具自身以外的呼叫，因此不能把它算成現有遊戲調參方式；本專案調整值仍以 JSON 為準。本索引保留兩組工具的原始合併映射。

**主要實作** [JSON 暫存與取代](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/JsonFile.cpp#L26) 與 [INI 讀取工具](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/File/IniFile.cpp#L47)

### F261 程序幾何與測試貼圖生成

**實作狀態** 遊戲已接入。

**用途與流程** PlaneMesh、BoxMesh、CylinderMesh、RampMesh 產生地面、平台、圓柱與斜坡頂點及索引，地形物件建立對應模型並同步碰撞形狀。SphereMesh 用於無人機子彈幾何，避免每次射擊重新建立 GPU 資源。Texture 也能產生純色、白色及 Checkerboard 圖片，地形使用格紋方便觀察尺寸與方向。

**設定與界線** 地形尺寸來自關卡物件 properties，生成器負責幾何，移動與碰撞仍走第 10 章。這些是固定形狀生成器，沒有布林建模、任意地形雕刻或動態拓撲編輯。變更尺寸時需透過地形 Setter 同步模型及 Collider，不能只改其中一邊。

**主要實作** [平台建立與幾何使用](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Terrain/StagePlatform.cpp#L11) 與 [Checkerboard 生成](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/Texture.cpp#L303)

### F262 Sprite、Billboard 與 Sprite Sheet 動畫

**實作狀態** 遊戲已接入。

**用途與流程** SpriteBase 提供四邊形貼圖與 UV 範圍，Animation2D 再將範圍按欄列分成動畫格，依 FPS 推進循環或非循環播放，非循環結束保留末格。LoadingScreen 使用這個動畫入口。SpriteBillboard 依攝影機建立朝向，遇到鏡頭重合或近垂直視角時保留穩定基準，粒子系統使用其描畫能力。

**設定與界線** 素材、格數與速度由具體使用端提供，Loading 來自 scene_flow 資料；粒子的 Atlas 另由自己的更新規則管理。這些元件提供平面圖像能力，沒有骨架式 2D 動畫編輯器。主動呼叫 Stop 會回到首格，自然播放結束則保留末格；實際顯示由 Sprite Draw 取 UV。

**主要實作** [Sprite Sheet 時間與格號](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Sprite/Animation2D.cpp#L6) 與 [Billboard 朝向](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Sprite/SpriteBillboard.cpp#L7)

### F263 遊戲內字型、文字與局部顯示

**實作狀態** 基本文字已接入，部分顯示與局部樣式僅確認共用 API。

**用途與流程** TextRenderer 以 DirectWrite 排版、Direct2D 描畫，同包載入 Noto Sans JP 與 MelodyLine。UI 可提交 UTF-8 或寬字串，選字型、粗細、大小、對齊與陰影，文字要求最後統一畫到 Back Buffer。`DrawStringPartial()` 還可按 UTF-16 顯示數裁切文字，避免截斷 Surrogate Pair，並接受局部字型與顏色覆寫。

**設定與界線** HUD、Loading 及選單已有基本、框內及 UTF-8 文字使用端。盤點修正　未找到 DrawStringPartial 的實際 UI 呼叫，不能宣稱已有打字機對話；顯示計時也留給未來呼叫端。局部樣式與文字描畫能力不等同已完成 NPC 對話系統。

**主要實作** [文字 API 與局部格式契約](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Text/TextRenderer.h#L42) 與 [部分文字實作](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Text/TextRenderer.cpp#L358)

### F264 球形敵彈批次繪製與材質樣式

**實作狀態** 遊戲已接入，本索引合併多項圖像能力。

**用途與流程** BulletRenderer 把位置、半徑、樣式編號、強度與動畫時間寫入 Structured Buffer，以 Instancing 一次提交多顆相同混合模式子彈。VS 生成面向鏡頭的四邊形，PS 裁成圓，重建半球法線，再合成 Fresnel 輪廓、流動分形雜訊、假光源明暗及高光，形成球形發光外觀並參與 HDR Bloom。

**設定與界線** `bullet_styles.json` 控制顏色、透明、雜訊及高光，支援不透明、加算與 Alpha；Alpha 在 Manager 排序後提交。它的假光照不讀場景方向光，圓形仍是平面 Impostor。此入口供敵方 BulletManager 使用，無人機子彈另走模型路徑，不能混為同一渲染器。

**主要實作** [Instancing 提交](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Projectile/BulletRenderer.cpp#L164) 與 [球形材質 Shader](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/BulletOrbPS.hlsl#L49)
