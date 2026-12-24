# Project working rules

## 專案作業規則

- 先閱讀 README.md，並以目前程式碼與本文件為準；只有使用者要求實作或修正時才修改，保留既有變更。
- V1（`D:\work\2026-DX11-3D-SSS`）是可選的移植參考，不得修改或刪除；一次移植使用者要求的功能，除非另有要求，保留已調整的數值與素材行為。
- 有檔案系統沙箱時，MSBuild 需要沙箱外執行以列舉 LocalAppData 下的 Microsoft SDK；這不代表允許 UAC 或系統管理員執行。
- 除非使用者明確指示，否則不要使用 Computer Use 自行檢驗結果。
- 搜尋與程式碼分析工具依任務自行選擇；CodeGraph、文字搜尋和其他可用工具皆可使用，不因工具名稱禁止使用。請 Claude 檢查時也遵循此原則。

### 範圍與第三方庫

1. **必須**：第三方庫的程式碼、命名、排版、註解、編碼、授權、目錄及專用建置設定維持原樣，包括 `third_party/`、`nuget_packages/` 及第三方附帶的整合檔案。已記錄的既有修改（`third_party/DirectXTK/SimpleMath.cpp` 以標準 include 取代 Toolkit PCH，見 README）保持現狀，不再擴大；若需求必須修改第三方，先停止並回報使用者。
2. **必須**：第三方型別、API、巨集、Windows 入口及匯出名稱沿用原名稱，不套用自製程式碼的命名規則。
3. **必須**：不在第三方目錄新增格式化設定，也不以編輯器或格式化工具批次重寫第三方檔案。
4. **慣例**：Microsoft DirectXTK 是整體風格的比較參考；V2 以本文件為準，不完整照搬外部專案規範。

### 建置設定與檢查

1. **必須**：沿用 C++20、v143、Unicode、`/utf-8`、Level 4 警告、標準相容模式及不使用 PCH 的自製程式碼設定；第三方專用設定保持原樣。
2. **必須**：建置前確認已安裝專案指定的 MSVC `v143` 工具組與 Windows SDK。若缺少必要元件，回報缺少的項目。程式碼變更以實際 `.vcxproj` 做必要的建置檢查，通常使用 Debug／x64。只有使用者明確要求時才建置 Release。
3. **必須**：文件變更採必要的文件檢查即可；未經要求不啟動遊戲。建置成功與遊戲畫面／操作確認分別說明。
4. **必須**：維持私人單人專案的最小必要檢查，不增加商業式流程、指標或繁瑣 gate；不自行 commit、push 或刪除使用者檔案。
5. **必須**：經授權提交時使用使用者既有的 Git 身分，提交訊息不得加入 AI 共同作者或署名。

## V2 自製程式碼規範

本節集中記錄 V2 的現有慣例與使用者已確認的要求。適用於後續新增、修改、測試及由 V1 遷移進來的自製程式碼。

- **必須**：已確認的要求；在使用者授權的修改範圍內遵守。
- **慣例**：新增或修改時預設採用；保留合理的現有例外，不據此自行做全專案重構。
- **允許**：可依實際用途選擇。
- **保留**：已確認保留或暫不處理的寫法，不因其他一般規則而強制修改。

### 共用架構

#### 架構與責任

1. **必須**：程式流程保持 `main -> Application -> Game`；main 只負責入口，Application 管理 Windows 與主迴圈，Game 明確安排遊戲更新及繪製。
2. **必須**：Scene 負責場景初始化、切換與光源／Toon 資料的安排；GameScene 持有 StageController 與 GameUIManager。StageController 判定勝敗，並協調 StageAreaController 的 Area 設定與 StageMechanismController 的機關，並將結果交回場景；GameUIManager 負責遊戲 UI。相機由 CameraManager 持有，模型載入、資源路徑及 Shader 預設由物件／資源層處理。
3. **必須**：Game 持有共用 ObjectManager 與 CollisionSystem，CameraManager 持有相機／控制器；Scene（經 `SceneDefinitionApplier`）將初始化完成的世界物件登錄至 ObjectManager，物件使用 shared_ptr 共持，長期觀察使用 weak_ptr。
4. **必須**：只為已實作的功能增加必要類別或抽象，不預先建立通用框架、包裝層或新管理系統。
5. **必須**：移植及整理時保留已調整數值、素材／資料行為與既有更新、輸入、動畫及繪製時序，除非使用者要求變更。

#### 所有權、智慧指標與生命週期

1. **慣例**：物件壽命與持有者一致、且不需要動態多型或共享時，直接作為成員持有。
2. **慣例**：唯一所有權使用 `std::unique_ptr<T>`；交接所有權時使用 `std::move()`。
3. **慣例**：共用所有權或共用實例使用 `std::shared_ptr<T>`；不要只為了方便傳遞而把所有物件改成 shared_ptr。
4. **必須**：完成載入後供使用端共用的唯讀資源維持唯讀介面。貼圖、Shader、靜態／骨骼模型與動畫 clip 使用既有的 `std::shared_ptr<const T>` 介面。
5. **慣例**：COM 資源使用 `Microsoft::WRL::ComPtr<T>` 管理所有權。
6. **必須**：其他平台資源依 API 要求釋放，例如 XAudio2 Voice 使用 `DestroyVoice()`，不套用一般 delete 或 COM 的釋放方式。
7. **慣例**：原始指標與參考表示借用，不表示所有權，也不延長對象壽命。
8. **必須**：物件刪除、場景切換或容器變動後，不再使用已失效的借用指標／參考；依既有設計清除借用或重新查找。
9. **允許**：需要觀察 shared_ptr 管理的對象而不延長其壽命時，可使用 `std::weak_ptr<T>`；不強制把 unique_ptr 所有權系統改為 shared_ptr／weak_ptr。
10. **慣例**：一般動態配置使用 `std::make_unique`／`std::make_shared`，避免以裸 new／delete 管理物件。
11. **允許**：private 建構子的 Manager 可使用 `std::shared_ptr<T>(new T())`，並立即交給智慧指標持有。
12. **必須**：共用 Manager 提供 `std::shared_ptr<T> GetInstance()`，每次回傳同一個實例。新增共用 Manager 前先確認：存在兩個實例時是否真的會出錯、將來是否一直只需要一個、用持有者成員或參數傳遞是否確實不可行。隨場景或關卡替換的狀態不做成共用 Manager。
13. **必須**：系統初始化與關閉保持明確，沿用 `Initialize()`／`Shutdown()` 及既有呼叫順序；資源由持有者在解構或明確關閉時釋放，不要求所有資源一律在建構子載入。
14. **必須**：共用資源資料與每個物件的 Transform、外觀、動畫播放狀態分開；每個物件持有自己的可變狀態。
15. **必須**：物件增刪與場景切換保持延後套用，不在走訪或回呼中清空世界；切換時先清舊世界再初始化新 Scene，失敗則清理半成品並回報。
16. **必須**：持有實體與只做查找的索引分開。刪除時依序解除訂閱、從索引與碰撞等登錄處移除，最後才釋放實體，不讓索引留下已失效的借用。
17. **必須**：換場景時保留下來的共用 Manager，若持有只屬於目前場景或關卡的狀態（物件、碰撞紀錄、追蹤對象、計時等），由該 Manager 的 `Clear()`／`Reset()` 清除，並由 `Game::ClearWorld()` 依借用的先後順序呼叫。新增這類欄位時，同時加進清除處理，避免狀態帶到下一個場景。
18. **必須**：物件與其部品取得共用 Manager（`ObjectManager`、`CollisionSystem`、`ParticleManager` 等）時，在使用處呼叫 `GetInstance()`，不經由建構子接收或存成參考成員。建構子只接收該物件自己的設定與對象（例如追蹤的目標）。`BulletManager` 不是共用 Manager，由 `Game` 持有，需要發射子彈的物件經由建構子接收。

#### 事件與回呼

1. **慣例**：接收者已知、需要回傳值或有固定先後順序時，優先直接呼叫。同一件事確實需要通知多個彼此獨立的接收者時，可採 Observer 式訂閱。關卡內的協調由所屬關卡持有，沿用已有的控制器。需要新增事件管理機制時，先確認現有回呼、控制器或佇列能否滿足需求。訂閱和待處理通知的生命週期跟隨擁有者，關卡專用的狀態不得放進全域 Singleton。需要回傳值的查詢，以及每幀大量發生的處理（物理、描畫、大量彈幕等），不經由通知。
2. **必須**：跨物件的關卡配置用資料 ID。延後執行時，依既有介面重新查找執行期 ID，或用 `std::weak_ptr` 取得當下仍有效的物件，並檢查是否已要求移除。依操作契約處理查找失敗。延後通知的 payload 應保存處理所需的值或 ID，避免持有可能先失效的借用。事件種類與 payload 須有明確型別契約。
3. **必須**：新增即時回呼或延後通知時，明確決定處理時點、同一幀的順序，以及回呼中新加的通知何時生效。涉及物件增刪或場景切換時，依「所有權、智慧指標與生命週期」的延後套用規則處理。回呼若能改變正在走訪的訂閱或佇列，採延後套用或走訪快照。回呼間若會互相通知，將後續通知排到明確的處理時點，避免即時重入形成遞迴連鎖。跨執行緒收到的遊戲通知只進入有同步保護的接收佇列，由主執行緒派發及修改世界。
4. **必須**：負責派送或仲介的類別只處理派送、查找與生命週期檢查，不放傷害計算等遊戲規則；規則由接收端或所屬控制器負責。

#### 資料檔與調整值

1. **必須**：設計上會調整的數值（手感、外觀、平衡、特效、動畫播放）只寫在 JSON 資料檔；C++ 只負責規則、驗證與套用。格式統一使用 JSON；INI／CSV 不用於遊戲調整值，CSV 等出現「多列、相同欄位」的表格資料時再決定。
2. **必須**：資料檔的位置依資料的擁有者決定：
   - `assets/stage/*.json`：每個關卡的配置與 Area 覆蓋（相機／光源／移動 profile）。
   - `assets/settings/*.json`：隨遊戲發行、跨關卡共用的調整值（描畫、角色動作與移動、特效），以及動畫素材本身的性質（檔案、循環、預設混合時間、Foot IK、朝向修正）與「動畫對動畫」的轉場（`*_animations.json`、`lucian_animation_transitions.json`）。Lucian 的播放速度與播放範圍由動作階段持有，放在各階段的 `playback`；動作事件放在各動作的 `events`。敵人的播放速度與動畫事件則放在 `enemy_robot_animations.json`。
   - 執行檔旁的 `config/*.json`：本機偏好與開發工具狀態（例如 `debug.json`），不放遊戲調整值。
3. **必須**：類型分工固定為三層。`XxxSettings`／`XxxDefinition` 是純資料（欄位、中性預設值、驗證），不讀檔也不套用到物件；每個資料檔由一個讀取實作負責 JSON 與 struct 的轉換（例如 `SceneDefinitionLoader`、`LucianDataLoader`），共用的 JSON 讀值、數值輸出與錯誤訊息集中於 `JsonData`；套用由持有者負責。
4. **必須**：struct 成員預設值只放中性值（0、1、false、空字串或「功能關閉」的安全值），不放調整值，也不在程式碼另存調整值的後備副本。Debug 的「重設」以重新讀取資料檔實作。
5. **必須**：`assets/settings/` 的資料檔是必要素材。缺檔、未知鍵、缺少必要鍵或驗證失敗時回報含鍵名的錯誤，依賴它的物件不建立（與關卡相同），保留原檔；全域描畫設定失敗時以中性值（陰影關閉）繼續並回報。足跡設定失敗時回報錯誤、停用足跡並繼續遊戲，保留原檔。`config/` 的偏好失敗時沿用預設值並保留原檔。
6. **慣例**：多個項目共用相同值時使用「`defaults` 完整列出共通值＋各項目只寫差異」的形式；鍵名使用 camelCase，檔案最上層放 `formatVersion`。
7. **保留**：以下數值留在程式碼，不視為調整值：CPU／Shader 共用布局與 `static_assert`、骨骼上限、數學常數、物理求解與演算法穩定用的 epsilon／步長、與模型素材綁定的值（節點與網格名稱、模型單位換算、模型與 Shader 路徑）。粒子貼圖的 atlas 配置與貼圖路徑一起放在資料檔。

#### 錯誤處理與資源路徑

1. **慣例**：依既有 API 使用 HRESULT、bool、空指標、錯誤字串或例外，不為了統一形式改寫所有錯誤處理。
2. **保留**：`JsonFile::Load()`／`Save()` 以例外通知失敗，由呼叫者處理；一般資源載入保留既有空指標／bool 加 error 的介面。
3. **必須**：資料檔讀取失敗的處理依「資料檔與調整值」；關卡配置（`assets/stage/*.json`）驗證失敗時回報錯誤、不載入該場景。任何情況都保留原檔；儲存先完成暫存檔再取代目標，避免失敗時破壞既有資料。
4. **必須**：資源相對路徑以執行檔位置為基準（`assets/…` 可由環境變數 `SSS_ASSET_ROOT` 指定的素材根目錄取代），集中由 `AssetPath::Resolve()` 解析，不依賴目前工作目錄。
5. **慣例**：資源路徑字串使用 UTF-8；Windows API 邊界使用該 API 要求的寬字串，避免重複散落轉換邏輯。
6. **必須**：`assert` 在 Release 不執行，不得在其中放必須執行的處理或有副作用的呼叫。Release 也需要察覺的失敗（丟棄事件、略過物件等），在 `assert` 之前另外回報或記錄。

#### Debug 開發工具與 Release 遊戲本體

1. **必須**：Debug 是開發工具版；Release 是純遊戲版。使用既有 `_DEBUG` 分隔接入點，不另外建立編輯／試玩階段或通用工具框架。
2. **必須**：F1 開發自由鏡頭切換、F2 碰撞體／法線顯示、F3 編輯器／除錯視窗，以及開發用場景切換快捷鍵只在 Debug 提供；F11 視窗切換等正常遊戲功能保持共用。
3. **必須**：Editor、配置 Writer、ImGui 面板、DebugManager、碰撞可視化、模型診斷報告及 ImGui 第三方實作在 Release 設為不參與編譯。遊戲端對工具的 include、成員、生命週期、更新、繪製、輸入攔截及專用 GPU 資源也必須以 `_DEBUG` 排除，不能只隱藏 F3。
4. **必須**：關卡配置資料、JSON 讀取／驗證、物件建立、Area、遊戲鏡頭、碰撞、繪製與音效不依賴 Editor／ImGui。Release 仍須讀取並使用已儲存的關卡、外觀、陰影及動畫設定。
5. **必須**：共用類別內的即時編輯同步、預設外觀快照、動畫預覽及素材設定寫入只在 Debug 編譯；正常建立關卡與套用已載入外觀使用同一份共用實作，不複製另一套遊戲流程。通用檔案工具與可供遊戲使用的鏡頭計算可保留共用。
6. **必須**：工具操作在既有安全更新位置套用，保留 Debug 的即時編輯與儲存行為；遊戲物件移動或死亡不回寫作者配置。新增功能時先決定屬於遊戲、工具或共用資料，不能讓 Release 必須建立工具物件才能運作。
7. **必須**：涉及上述邊界的修改，使用 Debug／x64 建置，並檢查 `.vcxproj` 與 `_DEBUG` 條件，確認 Release 排除工具來源與依賴。Release 建置仍須由使用者明確要求。建置、依賴檢查與實際遊玩驗證分別回報，未經要求不啟動遊戲。

### 子系統規則

#### 關卡機關

1. **必須**：關卡特有的條件、目標物件與反應關係由關卡 JSON 定義，沿用 Loader 驗證與 Debug F3 編輯流程。`StageController` 判定勝敗，並安排正常遊玩、演出與跳過的更新時點。`StageMechanismController` 是機關（開門、推進門等）的唯一執行窗口，關卡規則與演出事件都經由它，`StageDoor` 等執行端負責具體行為。`CutsceneSystem` 統一播放。`ObjectBase` 與 `JsonData` 的共用介面只處理各自的通用責任。
2. **必須**：區分「已達成的條件」、「某刻發生的通知」與「要求執行的操作」。需要留存或重建的結果放在狀態中，通知的接收端依自己的責任處理。一次性條件須明確定義重複達成與關卡重建時的行為，沿用既有機關規則。

#### Lucian 動作

1. **必須**：角色動作的「流程」與「機制」分開放置。流程指該動作的開始處理、更新、結束、專屬移動、落地處理與專屬的提前轉場預覽，每個動作放在自己的 `LucianAction_<動作名>.cpp`。目標自身的開始條件由 `CanStartAction()` 判斷，動作之間的接續規則依本節第 3 條放在 JSON。A／B 的揮刀與收刀等流程即使暫時相同，也各自保留，方便獨立調整時序與手感。機制指多個動作共用的計算（拔刀與方向、前進與轉向、旋轉、結束朝向等），放在 `LucianAction_AttackCommon.cpp`，檔名須表明共用。控制器只安排共用排程：`BeginAction` 依狀態呼叫該動作檔案的開始函式；每幀的更新、移動、落地處理與提前轉場預覽，由 `UpdateCurrentAction`、`ApplyMovement`、`UpdateLocomotionState` 及 `UpdateEarlyTransition` 查 `GetActionHooks()` 的表呼叫，沒有專屬流程的欄位留空即略過。落地處理仍在移動後的既有位置呼叫。
2. **必須**：Lucian 的動作設定、動作狀態與動畫的主清單集中在 `LucianActionTable.h`（`kActionSettings`／`kActionStates`／`kAnimations`），由讀取器、驗證、F3 和分類函式共用。狀態的分類（排他、空中動作、攻擊判定的形、可否作為接續目標）只在 `kActionStates` 設定，`IsExclusive()`／`IsAirAction()`／`IsAttack()` 只查表。依狀態分派的 switch（`CanStartAction`、`BeginAction`）列出所有狀態，省略 `default`，由 `#pragma warning(error: 4062)` 讓漏寫成為建置錯誤。每幀處理的表 `GetActionHooks()`（Update／Move／CheckGround／SelectEarlyTransition）每個狀態一列、依 `LucianActionState` 的順序排列，由 `static_assert` 檢查列數與順序；沒有專屬流程的狀態也要寫一列，欄位留空。
   - **慣例**：`BeginAction` 的簡短分派可把每個 `case` 寫成一行；`GetActionHooks()` 的表按欄對齊，讓每個動作的四種處理能橫向對照。需要註解或換行時，讓註解緊鄰對應分支或列。
   - **必須**：新增動作時補齊以下入口：`kActionStates` 一列（分類）、`GetActionHooks()` 一列、`CanStartAction` 與 `BeginAction` 各一個 `case`、`LucianAction_<動作名>.cpp`、`lucian.json` 的接續規則（第 3 條）。
   - **必須**：新增動作或改變動作讀取的設定欄位時，檢查 `ImGui_LucianSettings.cpp` 的 `GetFieldUsage()`，讓 F3 顯示該動作實際使用的欄位。這裡維護的是欄位顯示規則。
3. **必須**：動作之間的接續（連段、取消、長按派生、從一般狀態出招）與其時機，只寫在 `lucian.json` 的接續規則（各動作的 `transitions` 與最上層的 `freeTransitions`），程式只負責讀規則與執行。不在動作檔案或控制器裡寫死「某動作在某時間按某鍵接某動作」；目標動作自身的條件（例如二段跳次數）才寫在 `CanStartAction()`。需要新種類的輸入或條件時，擴充 `LucianTransitionInput` 或規則欄位，而不是寫特例。

### C++ 與 Shader 規則

#### 初始化與空指標檢查

1. **必須**：Header 只宣告 `std::unique_ptr` 成員，不在 Header 內呼叫 `std::make_unique` 建立成員；在對應 `.cpp` 的 `Initialize()` 中建立並初始化，沿用專案既有模式。
2. **必須**：取得可能為空的指標時，先保存結果，確認有效後再透過同一個變數使用。適用於可能為空的 raw／smart pointer、`std::weak_ptr::lock()` 和可能回傳空值的 API。已有有效值保證的介面可直接依契約使用。空值時依功能需要略過操作、回報錯誤或提前返回，避免跳過與該指標無關的處理。指標只在單一區塊使用時可在 `if` 條件中宣告，需要在後面使用時可先宣告再檢查。

   ```cpp
   if (const std::shared_ptr<LucianSwordTrail> trail = m_Trail.lock())
   {
       trail->EndSegment(streamId);
   }
   ```

#### 類別與介面

1. **必須**：只建立具體派生類別，不直接建立抽象基底；多型基底提供 virtual 解構函式，覆寫方法使用 `override`。
2. **慣例**：需要維護不變條件的 class 狀態放在 private，透過方法操作；struct 通常用於公開資料。明確作為資料容器的 class 可以保留公開欄位。
3. **慣例**：確定不作為繼承基底的具體類別可加 `final`；不要求為了形式一致替所有現有 class 補上 final。
4. **慣例**：需要禁止複製時使用 `= delete`；可由編譯器提供的特殊函式使用 `= default`。
5. **慣例**：依所有權需要提供移動操作；只有確實不會拋出例外時才標記 `noexcept`，不為了形式一致一律加上。
6. **慣例**：使用成員預設值、初始化列表及 `{}` 初始化；空指標使用 `nullptr`。
7. **慣例**：唯讀查詢使用 const 方法；字串、容器及較大的唯讀資料通常使用 `const T&`，小型數值通常傳值。
8. **必須**：DirectXMath 的 SIMD 型別依其 API 呼叫慣例傳遞，不套用任意固定的 byte 門檻。
9. **慣例**：必定存在的借用或輸出使用參考，可為空的對象使用指標；能清楚以回傳值表達結果時優先回傳值。
10. **允許**：在已實作的排程或所有權管理確實需要時使用 `friend`，不另外建立只為繞過存取限制的包裝層。
11. **必須**：成員依宣告順序初始化、依反序解構。成員之間有初始化或解構的依賴（例如以另一成員的參考初始化、解構時仍會存取 Manager）時，依依賴排列宣告順序，並以註解說明，避免調換順序造成錯誤。

#### 命名

1. **慣例**：類別、結構、enum 型別、型別別名與 namespace 使用 `PascalCase`，例如 `ResourceManager`、`MaterialData`、`RenderLayer`、`ColliderId`、`JsonFile`。
2. **必須**：共用基底類別以 `Base` 結尾，且設為抽象類別，例如 `ObjectBase`、`SceneBase`、`CharacterBase`。
3. **慣例**：函式與方法使用 `PascalCase`，例如 `LoadTexture()`、`Update()`。
4. **慣例**：區域變數及函式參數使用 `camelCase`，例如 `deltaTime`、`filePath`。函式內可變的 static 變數見第 8 條。
5. **必須**：區域 const 以是否為 `constexpr` 區分：非 `constexpr` 的 const（含計算結果）使用 `camelCase`，不因加上 const 就加 `k`；`constexpr` 具名常數不論宣告在函式內、匿名 namespace 或類別內，一律使用 `kPascalCase`，例如 `kFormatVersion`、`kStride`。
6. **慣例**：私有及受保護的非 static 成員變數使用 `m_` 加 `PascalCase`，例如 `m_Position`。
7. **慣例**：公開資料欄位使用 `PascalCase`，不加 `m_`，例如 `Name`、`Diffuse`、`ParentIndex`。
8. **慣例**：可變的 static 變數使用 `s_` 加 `PascalCase`，成員與函式內皆同，例如 `s_NextId`、`s_SelectedAnimation`，讓讀者看出它會跨呼叫保留值；static constexpr 固定常數依常數慣例命名。`GetInstance()` 內保存單例的 `instance` 為保留例外。
9. **慣例**：namespace 或類別範圍的具名固定常數使用 `kPascalCase`，例如 `kWindowWidth`、`kMaxBones`；下方明列的常數例外保留。
10. **慣例**：enum 使用 `enum class`，一般列舉值使用 `PascalCase`，例如 `Opaque`、`ReadOnly`；下方明列的全大寫值保留。
11. **慣例**：自製巨集使用 `UPPER_SNAKE_CASE`，例如 `SKINNING_MAX_BONES`。
12. **必須**：存取方法使用 `Get`／`Set`。只確認狀態、判斷是否能執行，或確認是否擁有、存在或已發生的布林函式，依語意使用 `Is`／`Can`／`Has` 開頭，例如 `IsGrounded()`、`CanJump()`、`HasJumpedThisFrame()`；執行操作並以 `bool` 回報成功與否的函式保留操作名稱，例如 `Initialize()`、`Load()`、`Save()`，不因回傳 `bool` 而改名。
13. **慣例**：輸出參數可用 `out` 前綴表明用途，例如 `outContact`、`outLocals`；既有 `error`、`intersectionPoint` 等名稱不要求全部改成 `out`。
14. **慣例**：不以 `b`、`p`、`i`、`f` 等型別前綴命名新識別字；名稱表達用途。
15. **慣例**：檔案名稱與主要型別同名，例如 `ResourceManager.h`／`ResourceManager.cpp`；工具函式及 Shader 檔案依其用途命名。
16. **必須**：資料型別與相關檔案的後綴有固定意義：
   - `Settings`：調整數值（速度、時間、強度、外觀等），純資料，例如 `LucianActionSettings`、`ShadowSettings`。
   - `Definition`：識別素材與結構（檔案、事件、配置、顯示名稱等），純資料，例如 `LucianAnimationDefinition`、`SceneDefinition`。
   - `Data`：一次讀進來的整包資料或已載入的素材資料，例如 `LucianCharacterData`、`ModelData`。
   - `Loader`／`Writer`：資料檔的讀寫實作，例如 `RenderingSettingsLoader`、`SceneDefinitionWriter`。
   - `ImGui_` 前綴：Debug 的編輯面板，例如 `ImGui_ShadowSettings`。
   - 函式 namespace 或有行為的類別不使用 `Settings`／`Definition`／`Data` 結尾。新型別不再使用 `Params`、`Preset`、`Desc` 後綴；既有的 `AlphaDitherParams` 暫時保留。
17. **慣例**：只有單一類別使用的設定 struct 巢狀在該類別內，例如 `FootIK::Settings`、`CharacterMovementComponent::Settings`；被關卡資料、編輯器、讀取器等多處使用的設定獨立成檔。
18. **慣例**：同一組功能的設定盡量放在同一個標頭；例如 Area 的移動與光源設定放在 `AreaSettings.h`，相機設定放在 `AreaCameraSettings.h`。不為每個小 struct 各開一個檔案。
19. **必須**：`bool` 變數、函式參數及資料欄位依語意以 `is`／`can`／`has` 開頭，名稱需表達實際狀態、能力、擁有、存在或已發生；依原有大小寫及成員前綴慣例命名，例如 `isGrounded`、`canJump`、`hasMoveInput`、`m_IsGrounded`、`m_CanJump`、`m_HasUsedDoubleJump`、`IsEnabled`。
20. **慣例**：`bool` 的語意詞彙固定：輸入用 `Pressed`（這一幀剛按下）、`Held`（持續按住）；尚未處理的請求用 `Requested`，放開輸入後仍保留的請求用 `Latched`（例如 `m_IsRunRequestLatched`）；設定開關用 `Enabled`；執行中用 `Active`；只在當幀成立用 `ThisFrame`。「有輸入方向」與「實際在移動」是不同的狀態，前者用 `HasMoveInput`，不叫 `IsMoving`。同一概念不並用 `Requested` 與 `Intent`。
21. **慣例**：表示每秒衰減率或混合率（例如 `1 - exp(-rate * deltaTime)`）的欄位與 JSON 鍵以 `RatePerSecond` 結尾，不叫 `Speed`；`Speed` 只用於單位時間的位移或旋轉量。

#### 語言與容器用法

1. **慣例**：具體型別能交代所有權、借用或重要轉型時，優先寫出型別。初始化式已清楚交代型別或用途時可用 `auto`，例如 `const auto found = entries.find(key);`。改寫型別時保留必要的型別轉換、`const`、參考及所有權語意。
2. **允許**：結構化繫結及 Lambda 物件使用 `auto`，不必為了移除 `auto` 而拆開結構化繫結或改用 `std::function`。Lambda 參數若能明確寫出具體型別，則使用具體型別。
3. **慣例**：一般顯式轉型使用 `static_cast`；必要的平台／API 邊界使用 `reinterpret_cast`，不新增不必要的 C 風格轉型。
4. **必須**：CPU／GPU 共用布局的必要大小、offset、對齊及容量條件以 `static_assert` 檢查。
5. **慣例**：Header 使用完整名稱、型別別名或前置宣告，避免在全域引入 `using namespace`；`.cpp` 可在適當範圍使用。
6. **慣例**：`[[nodiscard]]` 等屬性依實際誤用風險採用，不要求所有 bool／HRESULT 函式一律補齊。
7. **慣例**：自製識別字使用英文，保留第三方與外部契約的原名稱。
8. **慣例**：三元運算子適用於能一眼看懂的二選一，也可直接用於 `return`。括弧可用來標示條件的範圍，例如 `(isReady && hasInput) ? activeValue : idleValue`。條件或任一分支變複雜時，改用具名變數或清楚的 `if`。

9. **必須**：禁止使用指標的參考（例如 `T*&`、`const T*&`），也不得以型別別名隱藏相同寫法。需要輸出或更換指標時，使用回傳值或具名的結果 struct 表達；單純借用資料仍可使用原始指標。
10. **必須**：`return` 可直接串接少量、容易閱讀的布林條件；條件過多或過長而影響閱讀時，使用清楚的 `if` 判斷與提前返回，不以換行延續複雜的條件式。
    - **必須**：禁止巢狀三元運算子。三種以上的結果可用 `if / else if`、提前返回，或用 `switch` 分派列舉值。
11. **必須**：初始化、賦值、函式呼叫或 `return` 中的條件、轉型或巢狀呼叫過於複雜而難以閱讀時，先以具體型別及表達用途的區域變數保存結果，再使用該變數。簡單且清楚的運算可直接寫；保留原有判斷順序、短路、生命週期與行為，不為形式增加無意義的變數。
12. **慣例**：使用 `std::optional` 的條件和值不易分辨時，以 `has_value()` 明確判斷是否有值，確認後再取值；比較規則與實際狀態時，變數名稱應能區分兩者。
13. **必須**：圓周率與角度弧度轉換統一使用 DirectXMath（`DirectX::XM_PI`、`XM_2PI`、`XM_PIDIV2`、`XM_PIDIV4`、`XMConvertToRadians`、`XMConvertToDegrees`），不另外定義 π 常數，也不使用 `std::numbers::pi_v`。向量一次換算（例如 `degrees * (DirectX::XM_PI / 180.0f)`）因 `XMConvertToRadians` 只接受單一 `float`，可保留此寫法。

14. **慣例**：依操作選容器。依序走訪且長度可變用 `std::vector`，元素數量固定且在編譯時已知可用 `std::array`，需要依鍵查找時沿用既有對應表。查詢 `map／unordered_map` 用 `find()` 或 `contains()`，需要缺鍵時插入預設值才用 `operator[]`。需要穩定的關卡更新或派發順序時，從配置順序或明確的排程取得。
15. **必須**：容器增刪前，確認迭代器、參考與指標的有效範圍。世界物件的增刪依「所有權、智慧指標與生命週期」的延後套用規則處理。多型物件用符合所有權的指標保存，避免以基底型別按值存入造成切割。

#### 檔案、排版與註解

1. **必須**：自製 `.h`／`.cpp` 使用 UTF-8 BOM、CRLF；自製 Shader（`.hlsl`／`.hlsli`）使用 UTF-8、不含 BOM、CRLF。
2. **必須**：所有自製程式碼使用每層四個空白縮排，禁止 Tab 縮排；包含測試及遷移進來的程式碼。
3. **慣例**：檔案結尾保留最後換行；格式設定沿用根目錄 `.editorconfig`。
4. **慣例**：多行區塊使用 Allman 風格，大括號另起一行。
5. **必須**：`if` 的處理內容換行並使用大括號；單純的 `return` 可維持單行。簡短 getter、enum、空方法及其他清楚的單行控制流程可沿用現有寫法。
    - **必須**：`for`、`while` 的內容一律使用大括號並換行，即使只有一行也不省略，巢狀的 `for` 也要各自加大括號（`for (...) if (...) return false;` 這類寫法禁止）。`do ... while` 本來就有大括號，不受影響。
6. **慣例**：指標與參考符號貼型別，例如 `Camera*`、`const Camera&`。
7. **慣例**：Header 使用 `#pragma once`。
8. **慣例**：有對應 Header 的 `.cpp` 先 include 該 Header；只需要型別宣告時使用前置宣告。
9. **慣例**：include 保持清楚分組，沿用檔案現有順序；不新增全專案強制排序或未決定的行寬限制。
10. **必須**：自製 C++ 註解使用日文；第三方原有註解與授權保持原樣。
11. **慣例**：`.cpp` 內的函式依物件的一生排列，段落以日文標題分隔（例如 `// ===== 準備 =====`）：準備（建構、解構、`GetInstance`、`Initialize`、資源預載、設定值）→ 開始（`Begin`／`Open`／`Play`／`Start` 等）→ 每幀（`HandleInput`、`Update`、`Draw` 等由外部每幀呼叫的處理，依呼叫順序）→ 終了（`End`／`Stop`／`Close`／`Cancel`／`Shutdown`／`Clear`／`Reset` 等）→ 細部（檔內使用的計算、判定與查詢，依原有順序）。沒有內容的段落省略。匿名命名空間、`#if defined(_DEBUG)` 區塊與只在檔內使用的自由函式不拆開，位置以能編譯為準。

#### Shader 介面與命名

1. **必須**：CPU／HLSL 的資料布局、常數緩衝大小與對齊一致；矩陣沿用 `row_major`，register 必須對應 C++ slot。
2. **必須**：骨骼上限沿用 `shader/SkinningConstants.hlsli` 的唯一定義與 C++ 對應值，不另外複製 magic number。
3. **慣例**：HLSL 型別、buffer 及公開欄位採 PascalCase，區域變數／參數採 camelCase，函式沿用現有 PascalCase；入口 `main`、semantic、register 及既有 CPU／Shader 契約名稱保留。

#### 已確認保留及暫不處理的例外

1. **保留**：`ShaderSlots` 內既有未加 `k` 的名稱（`WorldViewProjection`、`Material`、`InstanceOverride`、`Bones`、`Light`、`FaceSDF`、`AlphaDither`、`Toon`、`DiffuseTexture`、`DitherTexture`、`AreaMaskTexture`、`FaceSDFTexture`、`DefaultSampler`、`FaceSDFSampler`）維持原名，不補 `k`；新增的 slot 依常數慣例使用 `kPascalCase`，如既有的 `kNormalDebug`、`kOutline`、`kShadow`、`kShadowMap`、`kShadowSampler`、`kShadowNormalBias`。
2. **保留**：`RampCollider::VertexCount`、`RampCollider::PlaneCount` 維持原名，不補 `k`。
3. **保留**：`SceneName::TITLE`、`GAME`、`RESULT` 維持全大寫。
4. **保留**：`SoundCategory::BGM`、`SE` 維持全大寫。
5. **保留**：`AnimationClip`、`Skeleton` 現有公開資料欄位與未加 `final` 的寫法暫不處理；不據此強制改成 private、增加 getter／setter 或補 final。
6. **保留**：`CollisionGeometry` 的 `intersectionPoint`、`centerPosition` 命名維持原樣，宣告與實作保持一致。

以上例外優先於一般慣例。第三方與外部契約不受 V2 命名規則約束。曾提出但尚未確認的全域 `g_` 前綴、120 字行寬、16-byte 傳值門檻、全面補 out／final／noexcept／nodiscard、固定 include 排序及格式化工具設定，不自動成為必須要求。

## 工具附錄

### 呼叫 Claude Code CLI

- 使用者要求請 Claude、Sonnet 或 Opus 提供意見時，直接用 Claude Code CLI 呼叫，並將回覆帶回目前對話。優先檢查 `$env:USERPROFILE\.local\bin\claude.exe`；即使 `Get-Command claude` 找不到，仍可用這個完整路徑執行。可先用 `--version` 確認，無須操作 Claude 桌面介面。
- 依使用者指定使用 `--model sonnet` 或 `--model opus`；兩者皆可時預設 Sonnet。若只是請 Claude 評估已整理的內容，用以下唯讀方式，將必要的背景與問題放進提示。

```powershell
$OutputEncoding = [Text.UTF8Encoding]::new($false)
$claudePath = Join-Path $env:USERPROFILE '.local\bin\claude.exe'
$claudePrompt = @'
請以繁體中文分析以下問題，只提供意見，不修改檔案。
在這裡填入必要的背景與問題。
'@
$claudePrompt | & $claudePath -p --model sonnet --no-session-persistence --output-format text
```

- `-p` 讓 CLI 印出回覆後結束；`--no-session-persistence` 不保留這次 CLI 對話。依任務選擇可用的搜尋與分析工具；唯讀審查應要求 Claude 不修改檔案，不因工具名稱預先停用工具。回報時標明使用的模型，以及它是根據摘要作答，還是有另外讀過原始碼。
