# 第 08 章　材質、光影與後處理

本章涵蓋 F131 至 F155。`Game::Draw()` 先建立 HDR 世界畫面及三層陰影，再繪製不透明物件、子彈、半透明物件與粒子。`PostProcessPipeline::Execute()` 依序安排 Bloom、Tone Mapping、Color Grading、Output Transform 及 FXAA，最後才疊加著地提示、HUD、文字及工具。未啟用的效果會被略過，輸出色彩轉換仍會執行。

盤點修正　README 保留了舊版「Tone Mapping 已合併 sRGB 輸出」及「粒子在後處理之後」的描述。本快照已將 Output Transform 拆成獨立 Pass，半透明世界與粒子也在 HDR 後處理之前。F155 是原清單的合併索引，內含調色與 FXAA 兩套能力，以下分別說明，維持既有編號。

本章的距離淡出與第 06 章攝影機遮擋淡化共用透明度入口。蒙皮姿勢由第 07 章提供；描邊及陰影只使用當幀結果，不再推進動畫。Debug 編輯入口見第 16 章。

### F131 Toon 卡通渲染

**實作狀態** 遊戲已接入。

**用途與流程** 把連續光照整理成明部與暗部，形成角色及地形的卡通外觀。模型 Pixel Shader 先取得基礎貼圖、材質色及表面法線，計算 Half Lambert，將它與外部陰影可視度相乘，再由 `ApplyToon()` 決定明暗混合，最後加入材質自發光及物件色彩覆寫。這條流程由一般靜態模型與骨骼模型共用。

**設定與界線** 光照及 Toon 值來自關卡的 Lighting Profile，可隨 Area 改變。實作使用單一方向光，沒有在此流程加入多點光源或完整 PBR 材質模型。Face SDF 材質會走 F135 的專用分支。

**主要實作** [ApplyToon 與 Shader 入口](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L92)

### F132 身體與臉部獨立 Toon 設定

**實作狀態** 遊戲已接入。

**用途與流程** 同一角色的臉與身體可以有不同陰影色、明暗門檻、柔和度及最低亮度。`ToonBuffer` 分別保存 `BodyToon` 與 `FaceToon`，Shader 以材質的 `FaceSDFEnable` 識別臉部，普通材質走身體分支；臉部停用 SDF 時，仍以臉部 Toon 值進行一般光照。

**設定與界線** 兩組值由場景 Lighting Profile 的 Toon 資料交給 `Renderer::SetToonParams()`。臉部識別依匯入材質資料，整個描畫批次使用相同判斷。開啟 Face SDF 時，部分一般 Toon 算法改由專用臉部算法接手，不能假設兩組參數的效果完全相同。

**主要實作** [BodyToon、FaceToon 與材質分支](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L50)

### F133 方向光、環境光與陰影色

**實作狀態** 遊戲已接入。

**用途與流程** 方向光提供世界中的主要入光方向與明部顏色，環境光給予整體底色，Toon 陰影色控制暗部的藝術表現。`Game::Draw()` 從目前場景取光源，再由 Renderer 寫入 GPU 常數；`ApplyToon()` 以基礎色乘上方向光或陰影色混合，最後另加基礎色乘環境光。

**設定與界線** 作者在關卡 Lighting Profile 設定，Area 可切換到另一組。環境光是常數色，不會自動分析天空或周圍反射；陰影色亦屬美術參數，沒有計算間接光反彈。這些色值在 Linear 空間使用，顯示轉換交給後處理末段。

**主要實作** [Renderer 光源與 Toon 常數更新](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Device/Renderer.cpp#L526)

### F134 Toon 明暗分界、柔和度與最低亮度

**實作狀態** 遊戲已接入。

**用途與流程** `ShadowThreshold` 決定落入明部或暗部的界線，`ShadowSmoothness` 控制界線寬度，`MinLight` 為一般 Toon 光照輸入設下限。`ApplyToon()` 先對 Half Lambert 與陰影乘積取最低亮度，再用 `smoothstep()` 形成明暗權重，因此同一張模型可以從硬邊切色調整到較柔和的明暗過渡。

**設定與界線** 數值來自身體及臉部的 Toon Profile。這些參數改變的是卡通分色規則，不會提高陰影貼圖解析度。Face SDF 分支還加入像素導數的抗鋸齒寬度，且沒有沿用一般 `MinLight` 計算，調整時要確認目前材質走哪一條分支。

**主要實作** [一般 Toon 的門檻計算](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L92)

### F135 Face SDF 臉部陰影

**實作狀態** 遊戲已接入。

**用途與流程** 用專用貼圖控制臉的明暗形狀，減少臉部幾何法線造成的碎裂陰影。`ComputeFaceSDFLighting()` 把光方向投影到頭部的水平面，依左右方向選 SDF 貼圖的 R 或 G 通道，再結合頭部前方與光線的關係。`ApplyFaceSDF()` 依臉部門檻產生分色，使用 `fwidth()` 為邊緣提供像素尺度的平滑。

**設定與界線** `rendering.json` 的 `lucian.faceSdfEnabled` 控制總開關，模型需要正確的臉部材質標記及 Face UV。這是依特定素材建立的風格化臉部光照；換模型時必須一起檢查貼圖、材質與 UV，僅開啟布林值無法自動適配任意角色。

**主要實作** [Face SDF 光照與分色](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L115)

### F136 依頭部骨骼姿勢更新 Face SDF 方向

**實作狀態** 遊戲已接入。

**用途與流程** 臉部陰影會跟著頭轉動，避免身體朝向與頭部朝向不一致時光照仍固定。`LucianCharacter::BindFaceSDF()` 取得當幀 Head 節點行列，組合角色模型的世界姿勢，再建立前、右、上三個方向與頭部位置，交給 `Renderer::SetFaceSDF()`。Shader 用這些方向判斷光從臉的哪一邊照入。

**設定與界線** Head 節點名稱與模型軸向是素材契約，初始化時缺少必要節點會失敗。它依賴動畫與程序姿勢已完成的當幀資料，和 F135 的貼圖算法配合。方向更新本身沒有新增頭部注視或看向目標的動畫功能。

**主要實作** [Head 骨骼與 SDF 方向更新](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/LucianCharacter.cpp#L1164)

### F137 臉部外部投影獨立取樣

**實作狀態** 遊戲已接入。

**用途與流程** 保留 Face SDF 的臉部自體明暗，同時讓其他物件的投影可以影響臉。`ComputeFaceCastShadowVisibility()` 從頭部基準位置往光源方向偏移，再以 `ComputePointShadowVisibility()` 取一次世界陰影可視度，乘進臉部 SDF 光照輸入。取樣點沿光方向移動，用來減少自己的頭髮或頭部造成額外遮蔽。

**設定與界線** `lucian.faceCastShadowEnabled` 與 `faceShadowSampleOffset` 位於 `rendering.json`。這是一個頭部附近的代表點，整張臉共用該結果，沒有逐像素解析外部陰影。偏移過大也可能略過靠近頭部的遮擋，需依素材調整。

**主要實作** [臉部外部投影取樣](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L135)

### F138 Alpha Dither 透明度處理

**實作狀態** 遊戲已接入。

**用途與流程** 把連續透明度轉成螢幕上的保留與丟棄像素，讓一般模型使用裁切方式呈現淡化。`ApplyAlphaDither()` 合成材質 Alpha、近遠距離淡出及攝影機遮擋透明度，再取樣重複鋪排的 Dither 貼圖；透明度低於圖樣值時執行 `discard`。描邊分支也使用相同入口，讓本體與外框一起淡出。

**設定與界線** 圖樣大小、近遠距離位於 `rendering.json`，遮擋透明度來自 CameraInteractionState。此實作沒有時間抖動累積，低透明度會保留可見的點狀圖樣。它也不會因為改變 Alpha 自動把物件搬到另一個 RenderLayer。

**主要實作** [Alpha Dither 合成與像素裁切](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L62)

### F139 攝影機近距離淡出

**實作狀態** 遊戲已接入。

**用途與流程** 鏡頭太靠近模型時逐漸降低可見度，避免角色或牆面佔滿畫面。Shader 以每個像素的世界位置到攝影機的距離，將 `NearFadeEnd` 至 `NearFadeStart` 換成由零到一的權重，再送入 Dither 裁切。因此模型靠近鏡頭的一側可以比遠側更早淡出，無須修改幾何。

**設定與界線** 全域預設位於 `defaultAlphaDither`，Lucian 有獨立的 `lucian.alphaDither`，物件還能覆寫距離。它不會推開攝影機或改變碰撞，與第 06 章的避障是兩項配合的能力。停用近距離淡出時，解析器會提供不產生近淡出的參數。

**主要實作** [近距離權重與 Dither](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L62)

### F140 遠距離物件淡出

**實作狀態** 遊戲已接入。

**用途與流程** 物件超過指定距離後漸漸消失，降低遠處物件直接跳出的突兀感。`ApplyAlphaDither()` 把 `FarFadeStart` 至 `FarFadeEnd` 轉成由一到零的權重，與基礎透明度和近淡出結果相乘。本快照共用預設為 50 至 55 世界單位，但各物件可選擇停用或覆寫。

**設定與界線** 設定在 `rendering.json` 及物件攝影機互動資料。這是像素可見度處理，物件的更新、AI、碰撞與資源仍然存在；不能把它視為距離停用或 LOD 系統。部分特殊繪製路徑會主動停用遠淡出，查畫面時要確認使用哪個綁定入口。

**主要實作** [遠距離淡出權重](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L70)

### F141 每物件的距離淡出開關與覆寫

**實作狀態** 遊戲已接入。

**用途與流程** 讓不同物件使用共通距離或局部例外，例如角色、建築、子彈不必同時消失。`ResolveCameraDitherParams()` 先複製預設值，再檢查近淡出與遠淡出的開關；啟用時只以存在的 optional 距離覆寫，停用時則取消對應淡出。Renderer 在物件繪製前將解析結果與當前遮擋透明度一起綁定。

**設定與界線** 預設來自 `rendering.json`，物件資料來自關卡的 CameraInteraction 設定與個別發射物設定。覆寫只影響該物件，不修改共用材質。可見度仍由 Shader 決定，物件碰撞與生命週期不受這些開關控制。

**主要實作** [距離設定解析](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/AlphaDitherResolve.h#L9)

### F142 模型外擴描邊

**實作狀態** 遊戲已接入。

**用途與流程** 模型先正常繪製，再以正面剔除重畫向法線外擴的外殼，只露出背面形成輪廓線。`StaticModel::Draw()` 與 `SkinnedModel::Draw()` 的外觀版本負責額外提交，VS 使用完成蒙皮及縮放補正後的法線外推，PS 在描邊模式輸出設定顏色並保留材質 Alpha 與 Dither 規則。

**設定與界線** `Outline.IsEnabled` 決定是否提交第二次描畫，骨骼模型沿用本幀骨姿勢。這是幾何外殼輪廓，效果受網格拓撲、硬邊與深度遮擋影響，沒有額外的螢幕空間內部線條偵測。描邊也會增加模型提交成本。

**主要實作** [靜態模型的描邊提交](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Model/StaticModel.cpp#L104)

### F143 依距離調整描邊寬度

**實作狀態** 遊戲已接入。

**用途與流程** `ComputeOutlineExpansion()` 用物件原點到攝影機的距離，在近距離外推量與遠距離外推量之間插值，使同一物件隨距離改變輪廓厚度。範圍以外維持端點值，近遠距離相同時使用階段切換。計算結果供整個物件使用，避免同一模型不同頂點因距離略差而產生不一致厚度。

**設定與界線** `nearDistance`、`farDistance`、`nearExpansion`、`farExpansion` 在 `rendering.json` 的 Outline 分組。外推量使用世界單位，沒有直接保證固定像素寬度；畫面解析度、透視、縮放與網格法線仍會改變觀感。

**主要實作** [描邊距離與外推計算](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/Outline.hlsli#L16)

### F144 按物件類型管理描邊

**實作狀態** 遊戲已接入，Debug 可編輯。

**用途與流程** `DecodeOutline()` 先讀完整 defaults，再為地形、Lucian、兩類敵人、Goal、建築及玩家劍與無人機合成各自設定。`SceneDefinitionApplier` 建立世界物件時，把對應類型的值交給物件外觀；Debug 調整共用設定時，也會更新現有對象，因此同類型的全部物件能一致變更。

**設定與界線** 資料存於 `rendering.json.outline`，各類型只需寫與 defaults 不同的值。本快照 Lucian、本體劍及無人機都已開啟描邊。它是類型共用的作者設定，關卡中的每個物件仍有自己的 Tint，兩者的保存位置不同。

**主要實作** [描邊類型及 defaults 合成](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Settings/RenderingSettingsLoader.cpp#L156)

### F145 每物件 Tint 與 Flash 色彩覆寫

**實作狀態** 遊戲已接入。

**用途與流程** `ModelAppearance::Parameters` 保存單一物件的 Tint 與 Flash。Tint 乘上本來顏色及 Alpha，Flash 以強度混入指定色，受擊邏輯可藉此閃紅；模型每次繪製前由 `Renderer::SetInstanceOverride()` 更新共用 GPU 常數，Shader 最後套用，不必為每個角色複製模型材質。

**設定與界線** 關卡可保存物件 Tint，Flash 的持續與消退由角色受擊流程管理。共享模型與材質保持不變，故兩個共用模型的物件能各自著色。Flash 本身沒有時間控制，單純設定值後不會自動消失；Alpha 也不會自動改變繪製層。

**主要實作** [物件外觀資料](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/ModelAppearance.h#L13)

### F146 每物件覆寫基礎色貼圖

**實作狀態** 共用能力已實作，無人機等使用端已接入。

**用途與流程** `SetTextureOverride()` 依材質編號保留物件自己的貼圖參照。StaticModel 或 SkinnedModel 描畫各 Mesh 時，查該材質的覆寫槽，交給 `ModelMaterial::SetGpu()` 選擇覆寫貼圖或模型原貼圖，並同步 `TextureEnable`。空指標或未成功載入的覆寫會退回預設貼圖。

**設定與界線** 編號以模型材質清單為準，圖片須符合該材質的 UV。這個入口覆寫 Diffuse／基礎色，不包含任意 Normal、Roughness 或其他貼圖通道，也不建立材質副本。盤點修正　它是程式端能力，不能據此推定已有玩家換裝或完整貼圖資產編輯器。

**主要實作** [貼圖選擇及材質綁定](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Material/ModelMaterial.cpp#L19)

### F147 建築貼圖 Alpha Cutout

**實作狀態** 遊戲已接入。

**用途與流程** 建築使用專用 Shader 包裝，在一般 Toon Pixel Shader 編譯時開啟 `BUILDING_ALPHA_CUTOUT`。主程式取基礎貼圖之後，先以 Alpha 0.5 為門檻執行裁切，讓樹葉、欄杆等貼圖透明區域不畫成完整矩形。建築陰影也有專用 Alpha 裁切 Shader，讓投影保留同樣的鏤空形狀。

**設定與界線** 路徑由 StageBuilding 的 Shader 載入決定，素材 Alpha 控制形狀。門檻寫在 Shader 內，目前沒有每材質獨立門檻設定。它是二值裁切，若素材需要半透明玻璃等效果，還須使用適合的混合與渲染路徑。

**主要實作** [建築 Alpha Cutout 分支](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/SU_Toon_AlphaDitherPS.hlsl#L166)

### F148 三層 Cascaded Shadow Maps

**實作狀態** 遊戲已接入。

**用途與流程** 將攝影機可見深度分成近、中、遠三段，各自建立方向光視圖及正交投影。`ShadowMapPass::Render()` 依序把投影物件畫入三層 R32_FLOAT 貼圖，正常場景 Shader 再依攝影機深度選擇對應層比較。近層用較小世界範圍覆蓋相同貼圖解析度，得到較細的近景陰影。

**設定與界線** `shadow` 分組提供距離、分層比例、投影餘量及品質；品質對應 1024、2048、4096。玩家可覆寫陰影品質。物件必須透過 ShadowCaster 路徑提交，超過最大距離的區域會淡回無遮蔽，沒有另外產生無限遠陰影。

**主要實作** [三層陰影建立與繪製](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/Shadow/ShadowMapPass.cpp#L192)

### F149 PCF 陰影濾波

**實作狀態** 遊戲已接入。

**用途與流程** 陰影比較不只取單一位置，`SampleShadowCascade()` 以設定半徑走訪鄰近 Texel，使用 Comparison Sampler 比較接收點深度，最後平均可見比例。它讓硬邊陰影的鋸齒較柔和，半徑為零時仍保留單點比較與取樣器本身的線性比較行為。

**設定與界線** `shadow.pcfRadius` 限於 0 至 3，最大為 7 乘 7 次比較，品質解析度也會影響世界中的濾波寬度。這個算法沒有依光源大小或遮擋物距離計算變化的半影，增加半徑主要是擴大固定範圍濾波，同時增加取樣成本。

**主要實作** [PCF 取樣迴圈](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/ShadowSampling.hlsli#L31)

### F150 陰影層間混合與穩定化

**實作狀態** 遊戲已接入。

**用途與流程** 接近分層邊界時，Shader 同時取當前與下一層並平滑混合；最後一層則混到無遮蔽，減少邊界突然跳變。CPU 建立各層時，用固定刻度半徑包住範圍，再把光空間中心對齊陰影 Texel，降低鏡頭移動及旋轉造成的陰影閃爍，並保留 PCF 邊界餘量。

**設定與界線** `cascadeBlendFraction` 控制混合比例，分層比例、最大距離及品質會一起影響穩定性。這些處理只減少離散採樣變化，不能保證任何鏡頭與場景都完全無閃爍；畫質資源建立失敗時程式保留舊資源。

**主要實作** [穩定包圍範圍與 Texel 對齊](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/Shadow/ShadowMapPass.cpp#L300)

### F151 陰影深度偏移、法線偏移與受光角度限制

**實作狀態** 遊戲已接入。

**用途與流程** 深度偏移在陰影比較前扣除數值，法線偏移則按世界 Texel 尺寸及表面背離光線的程度移動接收點，以減少自我陰影斑紋。`ComputeShadowVisibility()` 另外比較 NdotL 與門檻，背光面可直接判成陰影，再與設定的整體強度混合。

**設定與界線** `depthBias`、`normalOffsetScale`、`ndotlCutoff` 與 `strength` 位於 `rendering.json.shadow`。偏移過大可能讓投影與物體分離，過小則可能留下 Acne。F137 的臉部代表點取樣刻意略過一般法線偏移與受光角度強制陰影，不能用相同規則解釋臉部。

**主要實作** [接收點補正與陰影可視度](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/ShadowSampling.hlsli#L105)

### F152 HDR 浮點渲染

**實作狀態** 遊戲已接入。

**用途與流程** 世界畫面先畫入 `R16G16B16A16_FLOAT`，保留超過一的亮度，供 Bloom 與 Tone Mapping 使用。`PostProcessTarget::EnsureSize()` 建立可當描畫目標及 Shader 輸入的貼圖，只在尺寸改變時重建。`Game::Draw()` 把不透明、半透明、敵彈與粒子畫到這個流程內，後處理結束才畫 HUD 與文字。

**設定與界線** 此處的 HDR 指內部數值範圍，最終仍經 sRGB 輸出到一般 Back Buffer，沒有看到 HDR10 顯示器輸出流程。場景與工作目標共用視窗解析度，尚未提供獨立內部解析度比例。背景色也先轉 Linear 再清除。

**主要實作** [浮點描畫目標建立](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/PostProcess/PostProcessTarget.cpp#L5)

### F153 Exposure 與 PBR Neutral Tone Mapping

**實作狀態** 遊戲已接入。

**用途與流程** HDR 圖像在 Bloom 之後送入 Tone Mapping。Shader 先取非負 Linear 色，啟用時乘 Exposure，再用 `PbrNeutralToneMapping()` 壓縮高亮並適度降低高亮飽和度，輸出零至一的 Linear 色；停用時直接截限原始 HDR 色。之後還會經調色及獨立 Output Transform。

**設定與界線** `toneMapping.enabled` 與 `exposure` 位於 `rendering.json`，Exposure 驗證範圍為 0.01 至 16，沒有自動曝光量測。盤點修正　檔名與舊註解可能讓人以為此 Pass 直接輸出 sRGB，本快照的色彩轉換已移到後段獨立 Shader。

**主要實作** [PBR Neutral 與曝光入口](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/shader/ToneMappingPS.hlsl#L12)

### F154 Bloom 高亮提取、模糊與合成

**實作狀態** 遊戲已接入。

**用途與流程** `BloomPass::Execute()` 以半解析度取出超過門檻的亮部，交替執行水平與垂直模糊，再乘強度加回原始 HDR。提取可依亮度或 RGB 最大通道判定，因此也能讓飽和紅、藍材質產生光暈。流程放在 Tone Mapping 之前，模型、敵彈與粒子都可參與發光。

**設定與界線** `bloom` 保存開關、門檻、強度、模糊迭代數及最大通道提取選項，強度為零時整段略過。這是螢幕圖像的光暈，沒有對附近場景施加真正動態光源。HUD 在後處理後繪製，通常不會受這段 Bloom 影響。

**主要實作** [Bloom 提取、雙向模糊及合成排程](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/PostProcess/BloomPass.cpp#L63)

### F155 Color Grading 與 FXAA

**實作狀態** 遊戲已接入，本索引合併兩組功能。

**用途與流程** 調色先在 Tone Mapping 後的 Linear SDR 調整對比、飽和度及簡化冷暖倍率，超界後截限。Output Transform 接著轉成 sRGB；FXAA 使用顯示空間的鄰近像素亮度差估計邊緣並沿方向混合，處理完成才疊加 HUD。兩者由 `PostProcessPipeline::Execute()` 各自判斷開關。

**設定與界線** `colorGrading` 的對比與飽和度為 0 至 2，色溫為負一至一，`fxaa.enabled` 控制抗鋸齒。調色沒有 LUT 或自訂曲線，FXAA 也沒有歷史畫面、運動向量或 TAA。若要按技術能力重新計數，調色與 FXAA 應分列，本文件保留 F155 方便追溯原清單。

**主要實作** [後處理順序與獨立開關](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Graphics/Passes/PostProcess/PostProcessPipeline.cpp#L62)
