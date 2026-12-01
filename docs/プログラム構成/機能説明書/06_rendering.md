# 第 6 章　材質、光影與後處理

`Game::Draw()` 先準備 HDR 畫面並繪製關卡設定的天空盒，再畫三層陰影貼圖，接著把不透明物件、子彈、半透明物件與粒子畫進 HDR 畫面；`PostProcessPipeline` 依序做 Bloom → Tone Mapping → Color Grading → 輸出色彩轉換 → FXAA；最後才疊上 HUD 與文字。共用設定在 [rendering.json](../../../assets/settings/rendering.json)，光照與 Toon 設定在關卡 JSON 的 `lighting.profiles`。

本章 2026-11-20 核對繪製責任與入口；材質效果與各項調整值沒有在這次整理中逐項重測。

`Game` 決定階段順序，`Renderer::BeginOpaque/BeginTransparent/BeginWorldOverlay/BeginUI` 設定共通狀態；`ModelRenderer` 準備模型 shader、Toon、dither、Face SDF、骨骼與陰影繪製。`MeshRenderer`、Sprite、劍軌、敵彈、選單及全畫面 Pass 都經 `Renderer` 的 `Draw/DrawIndexed/DrawInstanced` 送出自製 DX11 繪製命令。文字與第三方後端另行處理。分層與保留依賴見 [繪製與初始化架構](../rendering.md)。

## 6.1 Toon 卡通渲染

把連續的光照切成明部與暗部兩階。臉與身體可以用不同的陰影色、分界位置、柔和度與最低亮度。光源是一盞方向光加環境光。

標題展示場景另外開啟「雙色模式」：不使用貼圖顏色，整個模型只用光色與陰影色兩種顏色呈現。

- **使用技巧**：Cel Shading——Half Lambert 乘上陰影可視度後，用 `smoothstep` 在門檻附近切出明暗；雙色模式改用 `step`（硬邊）在陰影色與光色之間二選一；光照在 Linear 色彩空間計算。
- **設定**：`lighting.profiles` 的 ambient、diffuse、direction、`toon.body`／`toon.face`（shadowColor、shadowThreshold、shadowSmoothness、minLight）；雙色模式由 `ToonAreaSettings.IsTwoToneEnabled` 控制，目前只有標題場景在程式中開啟。
- **限制**：只有一盞方向光，沒有點光源，也不是 PBR。
- **實作**：[SU_Toon_AlphaDitherPS.hlsl](../../../shader/SU_Toon_AlphaDitherPS.hlsl)、[Renderer.cpp](../../../Source/Graphics/Device/Renderer.cpp)、[SceneLightingSettings.h](../../../Source/Scene/SceneLightingSettings.h)

## 6.2 Face SDF 臉部陰影

臉部不用模型法線算明暗，改用一張專用貼圖決定陰影形狀，避免臉上出現破碎的陰影。陰影會跟著頭的轉動改變；其他物件投在臉上的影子另外取樣。

- **使用技巧**：SDF（Signed Distance Field）臉部陰影貼圖——把光方向投影到頭部的水平面，依光從左或右來選貼圖的 R 或 G 通道，和門檻比較得到明暗；邊緣用 `fwidth` 做像素尺度的抗鋸齒；每幀從 **Head 骨骼**取得前、右、上方向傳給 Shader；外部投影只在頭部附近取一個代表點查陰影貼圖。
- **設定**：`rendering.json` 的 `lucian.faceSdfEnabled`、`faceCastShadowEnabled`、`faceShadowSampleOffset`。
- **限制**：貼圖、材質標記與 UV 是成套的，換模型要一起換。
- **實作**：[SU_Toon_AlphaDitherPS.hlsl](../../../shader/SU_Toon_AlphaDitherPS.hlsl)、[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)（`GetFaceSDFDrawData` 提供頭部資料）、[ModelRenderer.cpp](../../../Source/Graphics/Model/ModelRenderer.cpp)（綁定 Face SDF）

## 6.3 Alpha Dither 半透明與距離淡出

所有「模型變透明」的效果都走同一個入口：鏡頭太近時淡出、距離太遠時淡出、擋住玩家時變半透明（見 4.5）、玩家死亡淡出、標題場景的角色淡入淡出。每個物件可以單獨開關或覆寫距離。

- **使用技巧**：**Alpha Dither（抖動透明）**——把各種來源的不透明度相乘成一個值，和螢幕上重複鋪排的 dither 圖樣比較，低於圖樣值的像素直接 `discard`。因為是「畫或不畫」而不是混色，模型不必做半透明排序，深度也照常寫入；描邊走同一個入口，本體與外框會一起淡出。近、遠淡出以像素到鏡頭的距離計算，所以同一個模型靠近鏡頭的部分會先消失。
- **設定**：`rendering.json` 的 `defaultAlphaDither`、`lucian.alphaDither`（圖樣大小、nearFadeStart／End、farFadeStart／End）；各物件的 `cameraInteraction` 覆寫。
- **限制**：低透明度時看得到點狀圖樣（沒有時間性抖動累積）。遠距離淡出只是不畫，物件的更新與碰撞仍在進行，不是 LOD。
- **實作**：[SU_Toon_AlphaDitherPS.hlsl](../../../shader/SU_Toon_AlphaDitherPS.hlsl)（`ApplyAlphaDither`）、[AlphaDitherResolve.h](../../../Source/Graphics/Material/AlphaDitherResolve.h)、[AlphaDitherParams.h](../../../Source/Graphics/Material/AlphaDitherParams.h)

## 6.4 模型描邊

模型外圍有一圈輪廓線，粗細隨距離變化，並依物件類型（地形、Lucian、敵人、Goal、建築、劍、無人機）分別設定。

- **使用技巧**：背面外擴法（Inverted Hull）——模型畫第二次，頂點沿法線往外推、改成剔除正面，只露出背面形成輪廓；外推量依物件到鏡頭的距離在近、遠兩個值之間插值。
- **設定**：`rendering.json` 的 `outline`（defaults 加各類型的差異值：nearDistance、farDistance、nearExpansion、farExpansion、color）。
- **限制**：外推量是世界單位，不保證固定像素寬；硬邊模型的輪廓可能斷開。每個物件多一次繪製。
- **實作**：[Outline.hlsli](../../../shader/Outline.hlsli)、[StaticModel.cpp](../../../Source/Graphics/Model/StaticModel.cpp)、[RenderingSettingsLoader.cpp](../../../Source/Graphics/Settings/RenderingSettingsLoader.cpp)

## 6.5 每物件的色彩與貼圖覆寫、Alpha Cutout

共用同一個模型的物件可以各自染色（Tint）、受擊閃色（Flash）或換基礎色貼圖。建築貼圖的透明區域（樹葉、欄杆）會被裁掉，投影也是鏤空的。

- **使用技巧**：Per-Instance 覆寫（繪製前更新常數緩衝，不複製材質）；Alpha Cutout（Alpha 低於 0.5 的像素 `discard`，陰影 pass 用同樣規則）。
- **建築貼圖**：建築模型取樣共用的 `diffuse_.png`。01、02、03、05 號模型修整了部分 UV，將取樣範圍向圖塊內縮，減少靠近邊界時取到相鄰圖塊。 [共用貼圖](../../../assets/model/buildings/diffuse_.png) · [建築載入](../../../Source/Object/Terrain/StageBuilding.cpp)
- **設定**：關卡物件的 Tint；Flash 的時間由受擊流程控制。
- **限制**：貼圖覆寫只有基礎色一個通道。Cutout 門檻寫死在 Shader。
- **實作**：[ModelAppearance.h](../../../Source/Graphics/Material/ModelAppearance.h)、[ModelMaterial.cpp](../../../Source/Graphics/Material/ModelMaterial.cpp)、[ModelRenderer.cpp](../../../Source/Graphics/Model/ModelRenderer.cpp)（建築 Cutout 陰影與 PS 恢復）

## 6.6 陰影

方向光的即時陰影，近處細、遠處粗，邊緣柔化，鏡頭移動時不閃爍。

- **使用技巧**：**Cascaded Shadow Maps**（三層，各自一張深度貼圖）；**PCF** 濾波（Comparison Sampler，最大 7×7）；層與層之間混合過渡；穩定化（包圍球半徑固定 + 光空間中心對齊到 texel，避免鏡頭移動造成陰影游動）；Depth Bias 與 Normal Offset 消除自我陰影斑紋（Shadow Acne）。
- **設定**：`rendering.json` 的 `shadow`（品質 1024／2048／4096、最大距離、分層比例、pcfRadius、cascadeBlendFraction、depthBias、normalOffsetScale、strength）；玩家可在選單覆寫品質。
- **實作**：[ShadowMapPass.cpp](../../../Source/Graphics/Passes/Shadow/ShadowMapPass.cpp)、[ShadowSampling.hlsli](../../../shader/ShadowSampling.hlsli)

## 6.7 HDR 與後處理

世界先畫到浮點格式的畫面，保留超過 1 的亮度，再依序做光暈、色調映射、調色與抗鋸齒。HUD 在後處理之後才畫，不受影響。

- **使用技巧**：HDR Render Target（R16G16B16A16_FLOAT）；Bloom（半解析度提取高亮 → 水平、垂直分離式模糊 → 加回原圖）；PBR Neutral Tone Mapping + Exposure；Color Grading（對比、飽和度、色溫）；輸出時才轉 sRGB；FXAA。
- **設定**：`rendering.json` 的 `bloom`、`toneMapping`、`colorGrading`、`fxaa`。
- **限制**：沒有自動曝光、LUT 調色、TAA，也沒有 HDR10 顯示輸出。
- **實作**：[PostProcessPipeline.cpp](../../../Source/Graphics/Passes/PostProcess/PostProcessPipeline.cpp)、[BloomPass.cpp](../../../Source/Graphics/Passes/PostProcess/BloomPass.cpp)、[ToneMappingPS.hlsl](../../../shader/ToneMappingPS.hlsl)

## 6.8 DesertStage 的沙地材質與天空盒

- **兩張沙地貼圖**：以新版細砂為底，依世界座標的雜訊遮罩局部混入風積沙。DesertStage 的覆蓋比例上限為 30%。距鏡頭 15～45 個世界單位時，兩張貼圖逐漸切換到較大的取樣尺度，讓遠處的砂紋重複得較疏。 [沙地 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl)
- **坡面明暗**：在既有 Toon 光照上依 Half-Lambert 的 0.58～0.87 區間平滑調整沙地亮度，最多壓低 23%。這讓坡面朝向提供額外的明暗差，角色與地形的投影仍由陰影貼圖處理。 [DesertStage 設定](../../../assets/stage/desert.json)
- **高度與雜訊的色彩變化**：terrainBlend 的 colorVariation 依世界高度與約 40 單位的大塊雜訊，把谷底往紅褐、稜線往暖亮的倍率混合；slopeShadeTint 讓背光坡暗下的部分偏冷。兩者未設定時倍率為 1，其他關卡外觀不變。 [沙地 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl) · [讀取](../../../Source/Scene/Definition/SceneDefinitionLoader.cpp)
- **距離霧**：畫完不透明物件、還沒畫半透明物件與粒子時，用全畫面處理讀取場景深度，換算每個像素到鏡頭的距離，再混入關卡的 backgroundColor。地形、角色、敵人、建築都套用同一套霧；深度為 1 的天空不變；不寫深度的半透明物件與粒子不加霧。關卡的 distanceFog 設定起點、終點與強度，DesertStage 從 5 個世界單位開始，到 60 個單位時基礎混色比例達到 14%，流動砂塵雜訊再調整霧的強度。DesertStage 的霧色取自天空盒 13 號原圖的地平線色帶，存為線性 RGB (0.606, 0.436, 0.326)。砂塵雜訊每 64 格重複，流動量在一個週期後歸零，長時間遊玩不失精度。霧與砂塵的六個數值可在 F3 的 Stage settings 即時調整，存檔寫回關卡 JSON。 [霧 Shader](../../../shader/DistanceFogPS.hlsl) · [DesertStage 設定](../../../assets/stage/desert.json)
- **天空盒**：關卡的 skyboxTexture 指定 DDS。Screaming Brain Studios 的 13 號橫十字 PNG 以 texassemble cube-from-hc 轉成單一 cubemap，六面各 512 × 512。HDR 畫面開始時用全畫面三角形繪製天空，取樣方向隨鏡頭旋轉而變。繪製後重新綁定場景深度，後續地形與物件蓋在天空前面。 [素材授權](../../../assets/texture/sky/License.txt) · [天空盒 Shader](../../../shader/SkyboxPS.hlsl) · [HDR 繪製](../../../Source/Graphics/Passes/PostProcess/PostProcessPipeline.cpp)

DDS 載入器接受單面 2D 貼圖和六面的單一 cubemap。DesertStage 使用的 DDS 已通過 Direct3D 11 WARP 的 sRGB cubemap 載入測試，Debug／Release x64 已建置。貼地流沙參見 7.7。 [DDS 載入器](../../../Source/Graphics/Material/Texture.cpp) · [粒子設定](../../../Source/Graphics/Particles/ParticleEmitterSettings.h) · [粒子深度淡出](../../../shader/ParticleEffectPS.hlsl)

## 6.9 沙地足跡

- **足跡**：共用的 FootprintTracker 根據角色移動、腳步事件與地面狀態記錄足跡，FootprintMap 在玩家附近的貼圖累積凹陷與邊緣，並隨時間更新。地形 Shader 以高度差調整法線與顏色，近距離再用視差遮蔽呈現深度。 [FootprintTracker](../../../Source/Object/Character/FootprintTracker.cpp) · [FootprintMap](../../../Source/Graphics/Passes/FootprintMap.cpp) · [地形 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl)
- **執行條件**：只在關卡有啟用中、帶 terrainBlend 的地面時執行；footprints.json 讀取失敗時停用足跡並回報欄位。
- **限制**：足跡改變材質光照與視覺深度，地形網格及碰撞高度保持原狀。實際畫面仍需遊戲內確認。
