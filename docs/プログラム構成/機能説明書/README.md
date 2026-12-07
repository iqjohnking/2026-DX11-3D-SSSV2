# V2 專案功能說明書

共 13 章、106 個條目，記錄目前已實作的功能、使用方式、運作邏輯與限制。

| 項目 | 內容 |
| --- | --- |
| 原始整理基準 | commit `beb1c1d`（Add animated title showcase with lighting controls and opening BGM） |
| 更新基準 | 2026 年 12 月 2 日的工作樹，HEAD 為 `ce93c78`（Lucian 輸入處理）。包含當日的折線軌道、無人機槍口特效與 F3 改版，以及工作樹中的粒子、HUD、場景流程與顯示處理變更。 |
| 近期章節更新 | 2026 年 12 月 6 日核對碰撞形狀、角色支撐與二段跳、鏡頭查詢及 Area 選取，並更新關卡擊倒條件、開門演出與 F3 編輯和儲存流程。 |
| 查證方式 | 閱讀原始碼、Shader 與設定檔；沒有實際執行遊戲驗證畫面與手感 |

功能內容依原始碼、Shader 與設定檔核對。各章保留先前的驗證記錄。繪製與初始化分工見[架構說明](../rendering.md)，資料的讀取與生效時機見[第 13 章](13_settings_data.md)，共用程式碼見 [11.6](11_resources.md#116-共用程式碼實作索引)。

程式連結指向專案檔案，不含行號；內容仍需依目前程式確認。

## 目錄

| 章 | 內容 | 條目數 |
| --- | --- | --- |
| [1 玩家動作與戰鬥](01_player_combat.md) | 移動、閃避、跳躍、連段、蓄力、判定、受擊、精準迴避、鎖定與換敵 | 12 |
| [2 劍與無人機](02_equipment_lockon.md) | 劍的掛接與收刀、無人機跟隨與瞄準、連射、抓機緩降 | 4 |
| [3 敵人](03_enemies.md) | 追蹤、繞障、放電與預警、彈幕、受擊與死亡 | 5 |
| [4 攝影機](04_camera.md) | 鏡頭模式、Spring Arm、避障、遮擋淡化、鎖定構圖、震動、閃避視野、鏡頭手法小辭典 | 10 |
| [5 動畫、IK 與晃動](05_animation_ik_secondary.md) | 骨骼動畫、混合、Root Motion、Foot IK、耳朵、裙擺、奔跑轉彎側傾 | 8 |
| [6 材質、光影與後處理](06_rendering.md) | Toon、Face SDF、Alpha Dither、描邊、平台貼圖圖集、陰影、HDR 後處理、沙地、天空盒與足跡 | 9 |
| [7 粒子、劍光與演出](07_effects.md) | 粒子系統、劍光軌跡、分身劍、死亡演出、沙漠流沙、精準迴避殘像 | 8 |
| [8 碰撞、地形與移動解算](08_collision_terrain.md) | 碰撞形狀、射線、子彈 Sweep、推擠、角色移動、高度圖地形、純碰撞平台 | 9 |
| [9 場景、關卡與遊戲流程](09_scene_flow.md) | 場景切換、標題展示、關卡 JSON、Area、折線軌道、勝敗、關卡機關與演出 | 8 |
| [10 HUD、設定、音效、輸入與視窗](10_ui_audio_input.md) | HUD、暫停、偏好、音效、輸入、視窗、UI 文字與輸入提示 | 10 |
| [11 模型、資源與共用繪製元件](11_resources.md) | 匯入、快取、素材路徑、文字、敵彈 Instancing、共用程式碼索引 | 6 |
| [12 編輯與偵錯工具](12_editor_debug.md) | F1 編輯模式、Scene Contents 與 Inspector、Lucian Editor、草稿、F2 Gizmos、Combat HUD、機關與足跡編輯 | 11 |
| [13 設定資料與讀取](13_settings_data.md) | 資料載入與驗證、編輯入口、儲存與生效時機 | 6 |

## 使用技巧總覽

想知道某個技巧用在哪裡，從這張表找。

| 技巧 | 用在哪裡 | 條目 |
| --- | --- | --- |
| 骨骼（Bone）階層動畫、GPU Skinning | 角色與敵人的動畫 | 5.1 |
| 骨骼掛接（Bone Attachment） | 劍掛右手與背部、無人機追左手、粒子掛電極 | 2.1、2.4、7.3 |
| 骨骼彈簧（Bone Spring） | 耳朵、裙擺（骨骼方案） | 5.6、5.7 |
| 質點彈簧布料（頂點模擬） | 裙擺（布料方案） | 5.7 |
| Two-Bone IK | 腳部貼地 | 5.5 |
| Root Motion | 跑步 180 度轉身 | 1.2、5.3 |
| 動畫混合（Cross Fade）、Early Exit | 動作之間的銜接 | 5.2 |
| 動畫事件／動作事件 | 判定開關、音效、粒子、敵人開火 | 5.4、1.8、3.4 |
| 射線（線段）檢測 | 鏡頭避障、遮擋判定、近戰隔牆、無人機瞄準與槍口、編輯器點選 | 4.4、4.5、1.8、2.2、2.3、8.3、12.2 |
| Bounding Box（AABB／OBB） | OBB 用於平台與建築的箱形碰撞。AABB 用於 Area 範圍、畫框與編輯器點選。 | 8.1、4.4、9.5、12.2 |
| 膠囊／球碰撞體 | 角色身體、劍判定、放電範圍、腿部對裙子的碰撞 | 8.1、1.8、3.3、5.7 |
| Sweep（連續碰撞檢測） | 子彈路徑判定 | 8.4 |
| Sensor／Trigger | 精準迴避感測、Goal | 1.10、9.7 |
| Kinematic Character Controller、子步 | 角色移動、滑牆、跨台階、斜坡 | 8.6 |
| Spring Arm、指數平滑 | 鏡頭跟隨、無人機跟隨、收刀 | 4.3、2.2、2.1 |
| 目標 ID、畫面投影與方向評分 | 鎖定的維持、選敵與換敵 | [1.11](01_player_combat.md#111-鎖定的取得維持與解除)、[1.12](01_player_combat.md#112-選敵與左右換敵) |
| Alpha Dither（抖動透明） | 遮擋半透明、近遠淡出、死亡淡出、標題淡入淡出 | 6.3、4.5、7.6、9.2 |
| Alpha Cutout | 建築貼圖鏤空 | 6.5 |
| Toon（Cel Shading）、雙色模式 | 全部模型；標題場景 | 6.1 |
| SDF 臉部陰影 | Lucian 的臉 | 6.2 |
| 背面外擴描邊（Inverted Hull） | 角色、敵人、裝備 | 6.4 |
| Cascaded Shadow Maps、PCF | 方向光陰影 | 6.6 |
| HDR、Bloom、Tone Mapping、FXAA | 後處理 | 6.7 |
| 深度重建、Stencil 地面投影 | 近戰敵人的放電預警圈 | 3.3 |
| Billboard、Sprite Atlas、加算混合 | 粒子 | 7.3 |
| Ribbon Trail、Catmull-Rom 樣條 | 劍光 | 7.4 |
| GPU Instancing、Impostor | 敵方子彈 | 11.5 |
| Geometry Shader | 法線顯示（Debug） | 12.8 |
| 狀態機、資料驅動（JSON） | 玩家動作、連段、關卡、特效、音效 | 1.7、9.4、7.1 |
| 先行輸入緩衝 | 連段、落地跳躍 | 1.7 |
| 時間縮放（慢動作） | 精準迴避、標題展示 | 1.10、9.2 |
| 局部繞障（非 NavMesh） | 近戰敵人 | 3.2 |
| 非同步載入、DX11 Deferred Context | 關卡預載與 Loading | 11.2、9.1 |
| XAudio2 | 音效 | 10.5 |
| GameInput、Input Action 抽象 | 輸入 | 10.7 |


## DesertStage 使用的技術

依沙漠地形與畫面中各自負責的功能整理為 **10 項**。同一項可能使用多個演算法，也包含專案原有的共用功能；數量依此表的分組計算。

| 技術 | 沙漠中的用途 | 實作 |
| --- | --- | --- |
| 程序式高度圖生成 | 以雜訊、稜線與外圈地形產生 16 位元高度圖，中央保留平坦戰鬥區。 | [高度圖生成](../../../tools/generate_desert_heightmap.py) |
| 高度場網格 | 把高度圖像素轉成頂點與三角形，並以相鄰高度計算法線。多塊地形拼接，外圈共用相同的網格與碰撞格點。 | [高度場地形](08_collision_terrain.md#88-desertstage-高度圖地形) |
| 高度場接地與射線查詢 | 依三角面插值求高度與法線，供角色接地、Foot IK、敵人探路及線段碰撞使用。 | [HeightfieldCollider](../../../Source/Collision/HeightfieldCollider.cpp) · [地面查詢](../../../Source/Collision/EnvironmentSurfaceQuery.cpp) |
| 雜訊遮罩貼圖混合 | 以世界座標雜訊混合兩張沙地貼圖，改變沙面分布。 | [地形 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl) |
| 距離與高度材質變化 | 依距離切換貼圖尺度，並以高度與雜訊改變沙地顏色。 | [地形 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl) · [關卡設定](../../../assets/stage/desert.json) |
| Toon 光照與坡面著色 | 使用方向光、Toon 明暗與坡面光照調整沙丘明暗。 | [地形 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl) |
| Cubemap 天空盒 | 取樣 DDS 立方體貼圖，依鏡頭方向繪製天空。 | [天空盒 Shader](../../../shader/SkyboxPS.hlsl) |
| 深度重建距離霧與流動砂塵 | 從深度還原世界位置，以距離混入霧色，並用風向移動雜訊調整霧的強度。 | [距離霧 Shader](../../../shader/DistanceFogPS.hlsl) |
| 地面追蹤粒子與軟粒子 | 在玩家周圍循環產生風沙，粒子中心依高度場調整高度，並以場景深度淡化地面交界。 | [StageWeatherSystem](../../../Source/Scene/Stage/StageWeatherSystem.cpp) · [ParticleManager](../../../Source/Graphics/Particles/ParticleManager.cpp) · [粒子 Shader](../../../shader/ParticleEffectPS.hlsl) |
| 足跡貼圖與視差遮蔽 | 沙地使用共用足跡功能，以高度貼圖、法線與視差呈現角色留下的凹陷。 | [FootprintMap](../../../Source/Graphics/Passes/FootprintMap.cpp) · [地形 Shader](../../../shader/SU_Toon_AlphaDitherPS.hlsl) |

以上依目前程式、Shader 與設定整理；沙丘邊界、流沙在坡面的表現與 F3 地形修改後的即時同步仍待處理或確認。

## 設定檔位置

| 位置 | 內容 |
| --- | --- |
| `assets/stage/*.json` | 關卡：物件配置、Area、鏡頭 Profile、光照 Profile |
| `assets/settings/*.json` | 跨關卡共用：角色、敵人、子彈、粒子、渲染、UI、音效、標題展示、動畫素材定義與轉場 |
| 執行檔旁 `config/*.json` | 玩家偏好、Debug 工具版面（本機，不屬於作者資料） |

需要確認編輯內容何時套用時，見[儲存、重讀與生效時機](13_settings_data.md#136-儲存與重讀)。

## 尚未完成（只有入口或輸入）

| 項目 | 現況 |
| --- | --- |
| 互動與對話 | 輸入會呼叫 `TryInteract`，回傳未實作 |
| 自爆 | 有長按輸入，沒有效果 |
| 無人機 Program 射擊 | `TryFireProgram` 固定回傳 false |
| 必殺、恢復道具、手電筒、道具欄 | 只有輸入訊號 |
| 畫面外的鎖定目標提示 | 未實作 |
| 玩家改鍵 | 未實作 |
