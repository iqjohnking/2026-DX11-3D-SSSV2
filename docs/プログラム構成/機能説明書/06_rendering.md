# 第 6 章　材質、光影與後處理

`Game::Draw()` 先準備 HDR 畫面並繪製關卡設定的天空盒，再畫三層陰影貼圖，接著把不透明物件、子彈、半透明物件與粒子畫進 HDR 畫面；`PostProcessPipeline` 依序做 Bloom → Tone Mapping → Color Grading → 輸出色彩轉換 → FXAA；最後才疊上 HUD 與文字。繪圖設定見[第 13 章](13_settings_data.md)。

本章 2026-11-20 核對繪製責任與入口；材質效果與各項調整值沒有在這次整理中逐項重測。

`Game` 決定階段順序，`Renderer::BeginOpaque/BeginTransparent/BeginWorldOverlay/BeginUI` 設定共通狀態；`ModelRenderer` 準備模型 shader、Toon、dither、Face SDF、骨骼與陰影繪製。`MeshRenderer`、Sprite、劍軌、敵彈、選單及全畫面 Pass 都經 `Renderer` 的 `Draw/DrawIndexed/DrawInstanced` 送出自製 DX11 繪製命令。文字與第三方後端另行處理。分層與保留依賴見 [繪製與初始化架構](../rendering.md)。

## 6.1 Toon 卡通渲染

把連續的光照切成明部與暗部兩階。臉與身體可以用不同的陰影色、分界位置、柔和度與最低亮度。光源是一盞方向光加環境光。

標題展示場景另外開啟「雙色模式」：不使用貼圖顏色，整個模型只用光色與陰影色兩種顏色呈現。

- **使用技巧**：Cel Shading——Half Lambert 乘上陰影可視度後，用 `smoothstep` 在門檻附近切出明暗；雙色模式改用 `step`（硬邊）在陰影色與光色之間二選一；光照在 Linear 色彩空間計算。
- **設定**：`lighting.profiles`、`ambient`、`diffuse`、`direction`、`toon.body`、`toon.face`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **限制**：只有一盞方向光，沒有點光源，也不是 PBR。
- **實作**：[SU_Toon_AlphaDitherPS.hlsl](../../../shader/SU_Toon_AlphaDitherPS.hlsl)、[Renderer.cpp](../../../Source/Graphics/Device/Renderer.cpp)

## 6.2 Face SDF 臉部陰影

啟用 Face SDF 時，臉部皮膚用專用角度貼圖決定自體陰影。眼睛等位於身體材質的臉部特徵，依遮罩混合相同的臉部陰影。陰影會隨頭部轉動，其他物件投在臉上的影子另外取樣。

- **使用技巧**：FaceSDF_Angle.png 由頭部輪廓生成，像素值表示臉部的水平角度。Shader 從 Head 骨骼取得頭部座標，依光從右或左選 R 或 G 通道，再比較光源的水平角和像素的陰影邊界。明暗門檻和最低光量沿用身體 Toon，陰影顏色和邊緣柔和度沿用臉部 Toon，並以 fwidth 做抗鋸齒。外部投影在頭部附近取一個代表點，先乘入投影可視度，再做明暗判定。
- **設定**：`lucian.faceSdfEnabled`、`lucian.faceCastShadowEnabled`、`lucian.faceShadowSampleOffset`（`rendering.json`）。[第 13 章](13_settings_data.md)
- **限制**：貼圖、材質標記與 UV 是成套的，換模型要一起換。
- **實作**：[SU_Toon_AlphaDitherPS.hlsl](../../../shader/SU_Toon_AlphaDitherPS.hlsl)、[LucianCharacter.cpp](../../../Source/Object/Character/Lucian/LucianCharacter.cpp)（`GetFaceSDFDrawData` 提供頭部資料）、[ModelRenderer.cpp](../../../Source/Graphics/Model/ModelRenderer.cpp)（綁定 Face SDF）

## 6.3 Alpha Dither 半透明與距離淡出

所有「模型變透明」的效果都走同一個入口：鏡頭太近時淡出、距離太遠時淡出、擋住玩家時變半透明（見 4.5）、玩家死亡淡出、標題場景的角色淡入淡出。每個物件可以單獨開關或覆寫距離。

- **使用技巧**：**Alpha Dither（抖動透明）**——把各種來源的不透明度相乘成一個值，和螢幕上重複鋪排的 dither 圖樣比較，低於圖樣值的像素直接 `discard`。因為是「畫或不畫」而不是混色，模型不必做半透明排序，深度也照常寫入；描邊走同一個入口，本體與外框會一起淡出。近、遠淡出以像素到鏡頭的距離計算，所以同一個模型靠近鏡頭的部分會先消失。
- **設定**：`defaultAlphaDither`、`lucian.alphaDither`（`rendering.json`）。`objects[].cameraInteraction`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **限制**：低透明度時看得到點狀圖樣（沒有時間性抖動累積）。遠距離淡出只是不畫，物件的更新與碰撞仍在進行，不是 LOD。
- **實作**：[SU_Toon_AlphaDitherPS.hlsl](../../../shader/SU_Toon_AlphaDitherPS.hlsl)（`ApplyAlphaDither`）、[AlphaDitherResolve.h](../../../Source/Graphics/Material/AlphaDitherResolve.h)、[AlphaDitherParams.h](../../../Source/Graphics/Material/AlphaDitherParams.h)

## 6.4 模型描邊

模型外圍有一圈輪廓線，粗細隨距離變化，並依物件類型（地形、Lucian、敵人、Goal、建築、劍、無人機）分別設定。

- **使用技巧**：背面外擴法（Inverted Hull）——模型畫第二次，頂點沿法線往外推、改成剔除正面，只露出背面形成輪廓；外推量依物件到鏡頭的距離在近、遠兩個值之間插值。
- **設定**：`outline.defaults`、`outline`、`nearDistance`、`farDistance`、`nearExpansion`、`farExpansion`、`color`（`rendering.json`）。[第 13 章](13_settings_data.md)
- **限制**：外推量是世界單位，不保證固定像素寬；硬邊模型的輪廓可能斷開。每個物件多一次繪製。
- **實作**：[Outline.hlsli](../../../shader/Outline.hlsli)、[StaticModel.cpp](../../../Source/Graphics/Model/StaticModel.cpp)

## 6.5 每物件的色彩與貼圖覆寫、Alpha Cutout

共用同一個模型的物件可以各自染色（Tint）、受擊閃色（Flash）或換基礎色貼圖。建築貼圖的透明區域（樹葉、欄杆）會被裁掉，投影也是鏤空的。

- **使用技巧**：Per-Instance 覆寫（繪製前更新常數緩衝，不複製材質）；Alpha Cutout（Alpha 低於 0.5 的像素 `discard`，陰影 pass 用同樣規則）。
- **建築貼圖**：建築模型取樣共用的 `diffuse_.png`。01、02、03、05 號模型修整了部分 UV，將取樣範圍向圖塊內縮，減少靠近邊界時取到相鄰圖塊。 [共用貼圖](../../../assets/model/buildings/diffuse_.png) · [建築載入](../../../Source/Object/Terrain/StageBuilding.cpp)
- **設定**：`objects[].appearance.tint`、`objects[].properties.platformAtlas.top`、`sides`、`unitsPerCell`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)
- **限制**：貼圖覆寫只有基礎色一個通道。Cutout 門檻寫死在 Shader。
- **實作**：[ModelAppearance.h](../../../Source/Graphics/Material/ModelAppearance.h)、[ModelMaterial.cpp](../../../Source/Graphics/Material/ModelMaterial.cpp)、[ModelRenderer.cpp](../../../Source/Graphics/Model/ModelRenderer.cpp)（建築 Cutout 陰影與 PS 恢復）

### Platform Atlas

平台頂面和側面可以各自選擇貼圖圖集範圍。程式依面大小與每格的世界尺寸計算重複次數，只在選定範圍內重複 UV。取樣時依 mip 層級將範圍內縮，避免取到相鄰圖塊。一般繪製與陰影的 Alpha Cutout 共用同一套取樣。[平台網格](../../../Source/Graphics/Model/BoxMesh.cpp) · [共用取樣](../../../shader/PlatformAtlasSampling.hlsli) · [一般繪製](../../../shader/PlatformAtlasToonPS.hlsl) · [陰影](../../../shader/PlatformAtlasShadowPS.hlsl) · [F3 操作](12_editor_debug.md#123-inspector物件屬性)

## 6.6 陰影

方向光的即時陰影，近處細、遠處粗，邊緣柔化，鏡頭移動時不閃爍。

- **使用技巧**：**Cascaded Shadow Maps**（三層，各自一張深度貼圖）；**PCF** 濾波（Comparison Sampler，最大 7×7）；層與層之間混合過渡；穩定化（包圍球半徑固定 + 光空間中心對齊到 texel，避免鏡頭移動造成陰影游動）；Depth Bias 與 Normal Offset 消除自我陰影斑紋（Shadow Acne）。
- **設定**：`shadow` 下的 `quality`、`maxDistance`、`pcfRadius`、`cascadeBlendFraction`、`depthBias`、`normalOffsetScale`、`strength`（`rendering.json`）。`shadowQuality`（`config/player_preferences.json`）。[第 13 章](13_settings_data.md)
- **實作**：[ShadowMapPass.cpp](../../../Source/Graphics/Passes/Shadow/ShadowMapPass.cpp)、[ShadowSampling.hlsli](../../../shader/ShadowSampling.hlsli)

## 6.7 HDR 與後處理

世界先畫到浮點格式的畫面，保留超過 1 的亮度，再依序做光暈、色調映射、調色與抗鋸齒。HUD 在後處理之後才畫，不受影響。

- **使用技巧**：HDR Render Target（R16G16B16A16_FLOAT）；Bloom（半解析度提取高亮 → 水平、垂直分離式模糊 → 加回原圖）；PBR Neutral Tone Mapping + Exposure；Color Grading（對比、飽和度、色溫）；輸出時才轉 sRGB；FXAA。
- **設定**：`bloom`、`toneMapping`、`colorGrading`、`fxaa`（`rendering.json`）。[第 13 章](13_settings_data.md)
- **限制**：沒有自動曝光、LUT 調色、TAA，也沒有 HDR10 顯示輸出。
- **實作**：[PostProcessPipeline.cpp](../../../Source/Graphics/Passes/PostProcess/PostProcessPipeline.cpp)、[BloomPass.cpp](../../../Source/Graphics/Passes/PostProcess/BloomPass.cpp)、[ToneMappingPS.hlsl](../../../shader/ToneMappingPS.hlsl)

後處理完成後疊上 HUD 和文字，再將內部渲染畫面縮放到顯示輸出。變更畫面尺寸時會一起調整視窗與渲染目標。[畫面設定](10_ui_audio_input.md#109-視窗與執行環境) · [顯示縮放](../../../shader/DisplayScalePS.hlsl)

繪圖設定的區塊與 F3 調整範圍見[第 13 章](13_settings_data.md)。

## 6.8 DesertStage 的沙地材質與天空盒

- **沙地貼圖**：以細砂紋理為底，使用世界座標的雜訊混入風積沙。遠處會切換到另一組取樣尺度，減少紋理反覆出現的感覺。[沙地 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl)
- **坡面明暗**：依 Half-Lambert 值調整 Toon 渲染的亮度。角色與地形的投影仍由陰影貼圖處理。
- **高度與雜訊的色彩變化**：依地表高度和雜訊混合谷底與稜線的顏色。`slopeShadeTint` 調整背光坡面的顏色。
- **距離霧**：畫完不透明物件後，用場景深度求出像素到鏡頭的距離，再混入關卡霧色。天空，以及不寫深度的半透明物件和粒子，不套用距離霧。砂塵雜訊沿風向移動，位移每經過一個週期就折回。[霧 Shader](../../../shader/DistanceFogPS.hlsl)
- **天空盒**：關卡的 skyboxTexture 指定 DDS。Screaming Brain Studios 的 13 號橫十字 PNG 以 texassemble cube-from-hc 轉成單一 cubemap，六面各 512 × 512。HDR 畫面開始時用全畫面三角形繪製天空，取樣方向隨鏡頭旋轉而變。繪製後重新綁定場景深度，後續地形與物件蓋在天空前面。 [素材授權](../../../assets/texture/sky/License.txt) · [天空盒 Shader](../../../shader/SkyboxPS.hlsl) · [HDR 繪製](../../../Source/Graphics/Passes/PostProcess/PostProcessPipeline.cpp)

DDS 載入器接受單面 2D 貼圖和六面的單一 cubemap。DesertStage 使用的 DDS 已通過 Direct3D 11 WARP 的 sRGB cubemap 載入測試，Debug／Release x64 已建置。貼地流沙參見 7.7。 [DDS 載入器](../../../Source/Graphics/Material/Texture.cpp) · [粒子深度淡出](../../../shader/ParticleEffectPS.hlsl)

- **設定**：`objects[].properties.terrainBlend`、`distanceFog`、`backgroundColor`、`skyboxTexture`（`assets/stage/*.json`）。[第 13 章](13_settings_data.md)

## 6.9 沙地足跡

- **足跡**：共用的 FootprintTracker 根據角色移動、腳步事件與地面狀態記錄足跡，FootprintMap 在玩家附近的貼圖累積凹陷與邊緣，並隨時間更新。地形 Shader 以高度差調整法線與顏色，近距離再用視差遮蔽呈現深度。 [FootprintTracker](../../../Source/Object/Character/FootprintTracker.cpp) · [FootprintMap](../../../Source/Graphics/Passes/FootprintMap.cpp) · [地形 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl)
- **執行條件**：關卡有啟用中且設定 `terrainBlend` 的地面時才使用足跡。
- **F3**：Scene Contents 的 Footprints 可即時調整凹陷深度、邊緣高度與凹陷暗度，也可儲存及重新讀取共用設定。每關是否顯示足跡由該關的 Sand terrain 設定決定。[編輯方式](12_editor_debug.md#1211-機關與足跡編輯)
- **限制**：足跡改變材質光照與視覺深度，地形網格及碰撞高度保持原狀。實際畫面仍需遊戲內確認。
- **設定**：`windowSize`、`fadeSeconds`、`depth`、`rimHeight`、`darken`、`player`、`enemy`（`footprints.json`）。[第 13 章](13_settings_data.md)
