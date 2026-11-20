# V2 專案功能說明書

依系統分 12 章、86 個條目，說明每項功能「做什麼、怎麼做、用了什麼技巧、在哪裡調整、有什麼限制」。

| 項目 | 內容 |
| --- | --- |
| 原始整理基準 | commit `beb1c1d`（Add animated title showcase with lighting controls and opening BGM） |
| 更新日期 | 2026 年 11 月 20 日（繪製責任、初始化與相關連結的局部更新） |
| 查證方式 | 閱讀原始碼、Shader 與設定檔；沒有實際執行遊戲驗證畫面與手感 |
| 舊版 | [歷史快照](../archive/function_manual_a158467/README.md)：以 commit `a158467` 為準的 307 條逐項說明，要查更細的條件與例外時可參考 |

2026-11-20 局部核對第 6、7、9、10、11 章的繪圖層、物件初始化與相關實作路徑；其餘內容仍以原整理基準與章內記錄為範圍，沒有宣稱全部功能已重新驗證。繪製與初始化的完整責任分工見 [架構說明](../architecture/rendering.md)，文件分類見 [文件首頁](../README.md)。

各條目標題後的「原 F0xx」是舊版的條目編號，可以到舊版查詳細內容。程式連結指向目前的檔案，不含行號。

## 目錄

| 章 | 內容 | 條目數 | 舊版編號 |
| --- | --- | --- | --- |
| [1 玩家動作與戰鬥](chapters/01_player_combat.md) | 移動、閃避、跳躍、連段、蓄力、判定、受擊、精準迴避 | 10 | F001–F044 |
| [2 劍、無人機與鎖定](chapters/02_equipment_lockon.md) | 劍掛接、無人機瞄準與射擊、抓機緩降、鎖定與換敵 | 6 | F045–F065 |
| [3 敵人](chapters/03_enemies.md) | 追蹤、繞障、放電、彈幕、受擊與死亡 | 5 | F066–F086 |
| [4 攝影機](chapters/04_camera.md) | 鏡頭模式、Camera Arm、避障、遮擋淡化、鎖定構圖、震動 | 8 | F087–F108 |
| [5 動畫、IK 與晃動](chapters/05_animation_ik_secondary.md) | 骨骼動畫、混合、Root Motion、Foot IK、耳朵、裙擺 | 7 | F109–F130 |
| [6 材質、光影與後處理](chapters/06_rendering.md) | Toon、Face SDF、Alpha Dither、描邊、陰影、HDR 後處理 | 7 | F131–F155 |
| [7 粒子、劍光與演出](chapters/07_effects.md) | 粒子系統、劍光軌跡、分身劍、死亡演出 | 6 | F156–F174 |
| [8 碰撞、地形與移動解算](chapters/08_collision_terrain.md) | 碰撞形狀、射線、子彈 Sweep、推擠、角色移動 | 7 | F175–F193 |
| [9 場景、關卡與遊戲流程](chapters/09_scene_flow.md) | 場景切換、標題展示、關卡 JSON、Area、移動模式、勝敗 | 7 | F194–F207 + 新增 |
| [10 HUD、設定、音效、輸入與視窗](chapters/10_ui_audio_input.md) | HUD、暫停、偏好、音效、輸入、視窗 | 9 | F208–F251 |
| [11 模型、資源與共用繪製元件](chapters/11_resources.md) | 匯入、快取、預載、JSON、文字、敵彈 Instancing | 5 | F252–F264 |
| [12 編輯與偵錯工具](chapters/12_editor_debug.md) | F1 編輯器、Inspector、存檔、F2 Gizmos、F3 工具 | 9 | F265–F307 |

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
| Bounding Box（AABB／OBB） | 地形與建築碰撞、鏡頭避障的求交對象、Area 範圍、編輯器點選 | 8.1、4.4、9.5、12.2 |
| 膠囊／球碰撞體 | 角色身體、劍判定、放電範圍、腿部對裙子的碰撞 | 8.1、1.8、3.3、5.7 |
| Sweep（連續碰撞檢測） | 子彈路徑判定 | 8.4 |
| Sensor／Trigger | 精準迴避感測、Goal | 1.10、9.7 |
| Kinematic Character Controller、子步 | 角色移動、滑牆、跨台階、斜坡 | 8.6 |
| Spring Arm、指數平滑 | 鏡頭跟隨、無人機跟隨、收刀 | 4.3、2.2、2.1 |
| Alpha Dither（抖動透明） | 遮擋半透明、近遠淡出、死亡淡出、標題淡入淡出 | 6.3、4.5、7.6、9.2 |
| Alpha Cutout | 建築貼圖鏤空 | 6.5 |
| Toon（Cel Shading）、雙色模式 | 全部模型；標題場景 | 6.1 |
| SDF 臉部陰影 | Lucian 的臉 | 6.2 |
| 背面外擴描邊（Inverted Hull） | 角色、敵人、裝備 | 6.4 |
| Cascaded Shadow Maps、PCF | 方向光陰影 | 6.6 |
| HDR、Bloom、Tone Mapping、FXAA | 後處理 | 6.7 |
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

## 相較舊版快照（a158467）的變更

- **新增標題展示場景**：啟動後的入口與所有「回標題」都改到這裡；Lucian 自動表演連段，可旋轉光源、切換配色（9.2）。
- **新增雙色 Toon 模式**：Shader 多了只用光色與陰影色的模式，目前由標題場景使用（6.1）。
- **新增演出用的動作入口**：場景可以用假輸入驅動玩家的動作系統；演出期間不播動作音效、粒子與無人機射擊，並有獨立的演出不透明度（9.2）。
- **BGM**：新增標題專用曲；進入遊戲場景時切回共用 BGM；要求播放的曲子已在播時不重播（9.3、10.6）。
- **劍光**：軌跡物件停用時不再記錄樣本（7.4）。
- 標題與結果畫面的貼圖更新。

## 設定檔位置

| 位置 | 內容 |
| --- | --- |
| `assets/stage/*.json` | 關卡：物件配置、Area、鏡頭 Profile、光照 Profile |
| `assets/settings/*.json` | 跨關卡共用：角色、敵人、子彈、粒子、渲染、UI、音效、標題展示、動畫素材定義與轉場 |
| 執行檔旁 `config/*.json` | 玩家偏好、Debug 工具版面（本機，不屬於作者資料） |

## 尚未完成（只有入口或輸入）

| 項目 | 現況 |
| --- | --- |
| 互動與對話 | 輸入會呼叫 `TryInteract`，回傳未實作 |
| 自爆 | 有長按輸入，沒有效果 |
| 無人機 Program 射擊 | `TryFireProgram` 固定回傳 false |
| 必殺、恢復道具、手電筒、道具欄 | 只有輸入訊號 |
| 畫面外的鎖定目標提示 | 未實作 |
| 玩家改鍵 | 未實作 |
