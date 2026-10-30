# V2 描畫流程紀錄

紀錄日期：2026-10-23。用途：日後撰寫專案介紹時參考。
這是當時程式碼與討論結論的快照，不是開發規則，也不是 AI 必讀文件。

## 當時已實作的順序

依據 `Source/Core/Game.cpp` 的 `Game::Draw()`，有有效 Scene 時的主要流程如下：

1. `Renderer::BeginFrame()`：準備畫面，清除背景與深度。
2. `ToneMappingPass::BeginScene()`：切換到浮點數 HDR 描畫目標。
3. `ShadowMapPass`：產生陰影貼圖，返回 HDR 描畫目標並綁定陰影資料。
4. `World3D`：繪製不透明 3D 世界，例如地形、角色、武器與敵人。
5. `ToneMappingPass::Execute()`：曝光、Khronos PBR Neutral Tone Mapping、sRGB 輸出轉換，寫到 UNORM 畫面。
6. `WorldTransparent`：直接在畫面繪製半透明物件，沿用 3D 深度但不寫入深度。
7. `ParticleManager::Draw()`：直接在畫面繪製粒子，依設定使用 Alpha 或加算混色。
8. Debug 版提交 Collider 可視化圖形，實際顯示在後續 Debug UI 階段。
9. 遊戲 UI 與操作提示：依 HUD 可見狀態、暫停狀態等條件繪製。
10. `ObjectManager::EndFrame()`：套用描畫期間的物件刪除要求，不是描畫 pass。
11. `Renderer::DrawText()`：繪製已提交的遊戲文字。
12. Pause 選單開啟時，繪製選單面板，再繪製選單文字。
13. Debug 版繪製除錯內容、Scene Editor 與 ImGui。
14. `Renderer::Present()`：顯示完成的畫面。

當時的場景色彩流程可簡寫為：

`不透明 3D（線性 HDR）→ Tone Mapping＋sRGB → 半透明物件 → 粒子 → UI／文字／選單 → Debug UI → Present`

當時 Bloom、Color Grading、FXAA 尚未接入 V2。Tone Mapping 與 sRGB 輸出轉換已合併在同一個 Shader。

## 當時設計的取捨

半透明物件與粒子保留在 Tone Mapping 後，是為了延續既有外觀。`SpritePS.hlsl` 先把線性顏色轉成 sRGB；`ParticlePS.hlsl` 使用 Raw 貼圖與乘算色，直接輸出顯示用顏色。兩者在普通 UNORM 畫面上混色。

因此只有不透明世界會受到目前 Exposure 與 Tone Mapping 影響；半透明及粒子的輸出不經過同一套處理，也不保留超出 UNORM 範圍的混色結果。這是階段性取捨，並非完整場景 HDR 後處理的最終安排。

## 已認可的後續分類方向（尚未實作）

分類依據是內容是否應參與場景亮度與色調，而不是只看不透明或半透明。

| 內容 | 預定處理位置 |
|---|---|
| 不透明場景、角色 | Tone Mapping 前 |
| 屬於場景的半透明物件、煙霧、火焰與發光粒子 | Tone Mapping 前，以線性 HDR 混色 |
| HUD、文字、選單、ImGui | Tone Mapping 後 |
| 著地圈、鎖定提示等世界座標提示 | 依用途決定；需要穩定辨識時可保留在 Tone Mapping 後 |

加入 Bloom 前，先確認哪些場景粒子要進入 HDR。這需要同步處理描畫順序、Shader 輸出、貼圖取樣及顏色輸入，不能只移動 `ToneMappingPass::Execute()` 的呼叫位置；也不能直接把顯示用 sRGB 數值當成線性 HDR 再處理。

這次只記錄現況與認可方向，沒有改變程式、素材或實際描畫順序。後續實作及外觀調整仍未進行；未建置或啟動遊戲驗證畫面。

## 後續實作：半透明特效加入 Tone Mapping

上述章節保留修改前快照。使用者隨後授權將基本半透明特效加入 Tone Mapping，程式已調整為：

`不透明 3D → 場景半透明 Billboard → 粒子 → Tone Mapping＋sRGB → 世界座標操作提示 → UI／文字／選單 → Debug UI → Present`

- 不透明 3D、場景半透明與粒子共用線性 HDR 描畫目標；半透明與粒子保留深度唯讀及原有 Alpha／加算混色設定。
- 粒子貼圖改以 ColorSRGB 取樣，GPU 將 RGB 解碼到線性空間；設定色仍依原方式補間，再以既有 ColorSpace 函式轉換 RGB，Alpha 不變。特效資料檔的數值未調整。
- 場景 Billboard 預設共用既有 ParticlePS 的線性乘算輸出；UI 與世界座標操作提示繼續使用 SpritePS 的顯示用輸出。
- 新增 WorldOverlay 描畫層，讓著地提示圈與同一物件持有的二段跳圈維持在 Tone Mapping 後，仍使用場景深度遮蔽及由遠到近排序。
- Bloom、Color Grading、FXAA 仍未加入。本次改變混色空間，特效亮度與疊色可能不同；未啟動遊戲確認外觀。

驗證：Visual Studio Community 2026 的實際專案 Debug／x64 建置成功。因原輸出目錄有另一個建置占用編譯資料庫，改用 build/HdrTransparent/ 下的獨立暫存與輸出目錄完成檢查；記錄見 build/HdrTransparent-Isolated-Debug-x64.log。未執行遊戲畫面驗證。

## 2026-10-24：FXAA、Bloom、Color Grading 接入

目前流程更新為：

`不透明 3D → 場景半透明 Billboard → 粒子 → Bloom → Tone Mapping → Color Grading → sRGB 輸出轉換 → FXAA → 世界座標操作提示 → UI／文字／選單 → Debug UI → Present`

- Bloom 依使用者選擇，從整張 HDR 場景抽取超過亮度門檻的部分，半解析度進行水平／垂直 Gaussian 模糊，再加回場景；不需要物件指定發光標記。
- Tone Mapping 繼續使用 Khronos PBR Neutral 與既有曝光設定，改為輸出線性 SDR，讓後續調色使用線性顏色。
- Color Grading 沿用 V1 的對比、飽和度及冷暖調整，沒有加入 LUT。
- sRGB 輸出轉換獨立為 OutputTransformPS，只執行一次。FXAA 沿用 V1 的邊緣濾波算法，但安排在 sRGB 之後，以顯示用輝度差判定邊緣；輸出不再重複做 sRGB 轉換。
- 著地提示、二段跳提示圈、HUD、文字、選單與 ImGui 都在上述效果之後，不接受 Bloom、調色或 FXAA。

責任分工：Game 安排世界與後處理、提示、UI 的先後；PostProcessPipeline 持有場景與兩張交替使用的工作圖，明確串接效果；BloomPass、ToneMappingPass、ColorGradingPass、FxaaPass 各自持有設定與 GPU 處理；FullscreenPass 只共用全螢幕繪製機制，PostProcessTarget 只管理浮點數描畫目標。效果不依賴 Scene、角色、ImGui 或 JSON。

設定保存在既有 assets/settings/rendering.json 的 bloom、colorGrading、fxaa 區塊，與既有 toneMapping 一起由 RenderingSettingsLoader 讀寫驗證。F3 的 Scene Contents → Global rendering settings／Inspector 可立即調整，沿用 Save rendering settings 與 Reload saved rendering settings。新增面板只編譯進 Debug；Release 讀取相同資料並執行相同效果。

資料初始值：Bloom 開啟，threshold=1、intensity=0.65、blurIterations=4；Color Grading 開啟但為中性值 contrast=1、saturation=1、temperature=0；FXAA 開啟。C++ 成員預設值保持效果關閉，不放這些調整值的後備副本。關閉 Bloom／調色／FXAA 時跳過對應處理。

驗證：實際 .vcxproj Debug／x64 與 Release／x64 建置皆成功，0 警告、0 錯誤；Release 排除新增 ImGui 面板。無視窗 WARP 使用實際各 Pass 與 Shader 驗證 Bloom 門檻及擴散、FXAA 邊緣與關閉行為、調色與曝光、八種效果開關組合、64×48／31×17／1×1 尺寸變更、深度目標復原、單次 sRGB 轉換；D3D11 Debug Layer 沒有警告或錯誤。設定檔副本驗證儲存／重載、未知鍵／缺鍵／錯誤值／錯誤型別／缺檔拒絕與保留原檔，沒有改動原素材進行測試。

檢查記錄位於 build/PostProcessChecks/。未啟動遊戲驗證實際畫面、F3 操作或效能；目前參數仍需依實際畫面調整。
