# 第十三章 音效

本章對應 F226 至 F235。原始碼固定於 `a158467b4fc2ca50f66253de83daeb976f22a2fc`，說明以靜態呼叫關係與現有設定為準，沒有聽取或執行遊戲驗證音效。

## 系統概觀與主要流程

啟動時 SoundDefinitionsLoader 讀取 sounds.json，ResourceManager 載入及快取 SoundData，SoundManager 把名稱、素材變體與設定註冊為可播放聲音。遊戲端透過 AudioSource 持有播放，或呼叫 PlayOneShot 交由管理器收尾。每次播放都由 XAudio2 SourceVoice 參照完整音訊資料，關閉時先銷毀 Voice 再釋放資料。

動作事件、無人機、敵人與場景決定何時播放，音效層處理素材選擇、播放速度及音量。玩家音量選項見第十二章，敵人放電與死亡見第五章，Lucian 事件編排見第十六章。本版本沒有世界座標音源、距離衰減或空間音效。

## 狀態解讀

停止、循環、一次性播放及 Ducking 有實際遊戲呼叫端。AudioSource 的暫停與恢復介面已實作，但目前未找到遊戲使用端。循環動作事件的管理分支已接入，不過現有動作事件尚未配置循環聲。以下保留這兩者的實際界線。

### F226 WAV 音效資料載入

**實作狀態**　遊戲已接入。

**用途與行為**　把檔案中的音訊樣本與格式讀成可交給 XAudio2 的 SoundData，並在格式不支援或檔案損毀時明確失敗。

**觸發與處理流程**　SoundData::Load 驗證 RIFF/WAVE 標頭與區塊邊界，讀取 fmt 和 data，處理奇數長度的填補位元組，再檢查聲道、採樣率、對齊及資料大小。ResourceManager 快取完成的音訊資料。

**設定與關聯**　素材路徑由 sounds.json 的 files 指定，資源層負責解析實際路徑；相同資料可供多個播放音源共用。

**界線與限制**　支援 PCM 8/16/24/32 bit 與 IEEE float 32 bit，包含相應 WAVEFORMATEXTENSIBLE。沒有 MP3、OGG 或壓縮 WAV 解碼，也沒有串流讀取。

**主要實作**　[SoundData.cpp 第 80 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundData.cpp#L80)。

### F227 命名音效定義與素材變體

**實作狀態**　遊戲已接入。

**用途與行為**　以穩定音效名稱把遊戲事件與實際素材分開，允許在資料檔調整分類、音量、循環及速度，不必修改呼叫端。

**觸發與處理流程**　Game 初始化時呼叫 SoundDefinitionsLoader::Load，逐一載入 Files 並 RegisterSound。讀取器驗證必要鍵及數值範圍；SoundManager 保存同名素材列表及 SoundSettings，拒絕重複名稱。

**設定與關聯**　assets/settings/sounds.json 使用 files、category、loop、volume、minSpeed、maxSpeed。左右腳步目前各配置兩個變體，播放時會隨機選擇。

**界線與限制**　所有素材會先完整載入，沒有執行中自動監看檔案。音效數值與字串有效也不代表一定能建立 XAudio2 Voice，註冊時仍會測試格式。

**主要實作**　[SoundDefinitionsLoader.cpp 第 7 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundDefinitionsLoader.cpp#L7)；[Game.cpp 第 124 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L124)。

### F228 一次性音效與隨機播放速度

**實作狀態**　遊戲已接入。

**用途與行為**　供揮劍、跳躍、命中、爆炸等短音效發出後自行播完，呼叫物件無須保存播放物件。

**觸發與處理流程**　PlayOneShot 先查音效名稱並拒絕循環定義，再建立 AudioSource 放入 m_OneShots。StartPlayback 隨機挑選素材變體，以 MinSpeed 至 MaxSpeed 的頻率比設定音高及速度，提交 XAudio2 buffer 並開始播放。

**設定與關聯**　各音效速度範圍與音量來自 sounds.json。腳步聲已使用 0.7 至 1.2 的速度變化，攻擊等多數目前維持倍率一。

**界線與限制**　每次都建立獨立播放資源，可以重疊。沒有同名同時發聲上限或防重播節流；無效名稱或循環設定回報失敗。

**主要實作**　[SoundManager.cpp 第 128 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L128)；[SoundManager.cpp 第 147 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L147)。

### F229 可持有與控制的 AudioSource

**實作狀態**　遊戲已接入。

**用途與行為**　讓 BGM、敵人移動聲、蓄力聲及勝利音效各自保存播放狀態，能停止或詢問自己那次播放。

**觸發與處理流程**　AudioSource::Play 向 SoundManager 取得來源 ID，再由 PlaySource 管理獨立 SourceSlot。重新播放會先停止舊 Voice，物件解構則 DestroySource。AudioSource 以 weak_ptr 借用管理器，管理器持有播放所需音訊資料。

**設定與關聯**　音效的分類與數值仍由註冊定義提供。來源 ID 與一次性播放共用同一底層 Voice 管理方式，但持有者決定何時停止。

**界線與限制**　同一 AudioSource 同時僅保存一個播放，重播會取代舊內容。這裡沒有世界位置、距離衰減、聲道平移或 3D 空間音效。

**主要實作**　[AudioSource.cpp 第 15 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/AudioSource.cpp#L15)。

### F230 循環音效播放

**實作狀態**　遊戲已接入。

**用途與行為**　讓背景音樂或其他明確定義為循環的聲音持續播放，直到來源停止、被取代或銷毀。

**觸發與處理流程**　StartPlayback 根據 IsLooping 把 XAUDIO2_BUFFER::LoopCount 設為 XAUDIO2_LOOP_INFINITE，整份資料提交一次後由 XAudio2 重複。Game 以 AudioSource 持有 Bgm，避免一次性管理器無法回收無限循環音。

**設定與關聯**　sounds.json 的 loop 為開關，目前 Bgm 設為 true。循環音走 PlaySource，PlayOneShot 明確拒絕循環定義。

**界線與限制**　循環範圍是整份音訊資料，沒有獨立前奏、循環起終樣本或跨段淡接設定。停止採 Voice 銷毀，不包含漸弱收尾。

**主要實作**　[SoundManager.cpp 第 169 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L169)；[TitleScene.cpp 第 13 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Scenes/TitleScene.cpp#L13)。

### F231 播放暫停、恢復與停止

**實作狀態**　停止已接入遊戲，暫停與恢復為共用能力。

**用途與行為**　底層提供保留播放位置的暫停與恢復，以及釋放當次播放的停止，讓來源持有者可以選擇不同生命週期操作。

**觸發與處理流程**　PauseSource 在有效且未結束的 Voice 上呼叫 Stop 並記錄 IsPaused；ResumeSource 呼叫 Start 繼續。StopSource 則 DestroyVoice、清除資料與名稱，之後重新 Play 會從頭建立。

**設定與關聯**　AudioSource 封裝這三種操作。停止已用於場景、敵人、蓄力及動作事件清理，暫停與恢復目前只有公開介面及實作。

**界線與限制**　盤點修正。未找到遊戲端呼叫 AudioSource::Pause/Resume，因此不能把遊戲暫停解讀為音訊也暫停。暫停選單目前主要以 Ducking 降低 BGM。

**主要實作**　[SoundManager.cpp 第 249 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L249)。

### F232 播放結束查詢與回收

**實作狀態**　遊戲已接入。

**用途與行為**　判斷音訊是否已播完，讓一次性聲音自動釋放，也讓勝利流程可以等音效結束再接受確認。

**觸發與處理流程**　IsSourceFinished 用 GetState 查 BuffersQueued，沒有 Voice 或來源時也視為結束。Game 每幀呼叫 SoundManager::Update，刪除已完成的 m_OneShots，AudioSource 解構再銷毀對應來源。

**設定與關聯**　持有來源可呼叫 IsFinished；IsPlaying 另外排除 IsPaused。StageFlowController 的勝利流程會同時等待角色、攝影機及勝利聲。

**界線與限制**　循環聲正常播放時不會自然結束，需主動停止。完成判斷由每幀查詢完成，沒有以 XAudio2 播放完成回呼驅動遊戲邏輯。

**主要實作**　[SoundManager.cpp 第 233 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L233)；[StageFlowController.cpp 第 96 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Stage/Flow/StageFlowController.cpp#L96)。

### F233 主音量與分類音量控制

**實作狀態**　遊戲已接入。

**用途與行為**　讓玩家分別調整整體、背景音樂與音效響度，同時保留作者對單一音效的音量設定。

**觸發與處理流程**　SetMasterVolume 更新 MasteringVoice；SetBgmVolume 與 SetSeVolume 記錄 0 至 1 倍率並重新套用所有來源。ApplyVolume 用音效本身 Volume 乘分類倍率，主音量再作用於最終混音。

**設定與關聯**　作者值在 sounds.json，玩家值在 player_preferences.json，Options 透過 Game::ApplyPlayerPreferences 交給 SoundManager。單一音效也有 SetVolume 共用介面。

**界線與限制**　作者 Volume 允許 XAudio2 範圍內大於一的增益，玩家分類選項限制 0 至 1。沒有動態範圍壓縮器、限幅器或環境混響。

**主要實作**　[SoundManager.cpp 第 347 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L347)；[Game.cpp 第 692 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Core/Game.cpp#L692)。

### F234 BGM Ducking

**實作狀態**　遊戲已接入。

**用途與行為**　在暫停選單或勝利演出期間壓低背景音樂，讓選單操作與演出音效更清楚，離開流程後可恢復。

**觸發與處理流程**　SetBgmDucking 保存 0 至 1 倍率並重套所有來源。ApplyVolume 僅對 BGM 把分類音量再乘 Ducking。Game 開啟暫停時設定選單倍率，恢復或清世界時設回一；StageFlowController 開始勝利時設定勝利倍率。

**設定與關聯**　暫停倍率位於 pause_menu.json，勝利倍率位於 victory.json。它與玩家 BGM 音量相乘，不改寫玩家原有選項。

**界線與限制**　目前直接更換倍率，沒有攻擊、保持與釋放的音量包絡。SE 類別不受影響，世界慢動作也沒有透過此功能自動調整音高。

**主要實作**　[SoundManager.cpp 第 320 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Audio/SoundManager.cpp#L320)；[StageFlowController.cpp 第 78 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Scene/Stage/Flow/StageFlowController.cpp#L78)。

### F235 動作與階段所屬音效的清理

**實作狀態**　動作事件分支已接入，目前資料未配置循環動作聲。

**用途與行為**　讓由動作事件開始的循環聲跟隨動作生命週期，避免招式中斷、切階段或角色結束後繼續無限發聲。

**觸發與處理流程**　EmitActionEvent 遇到 Sound 名稱時先詢問 IsLooping。循環聲建立可持有 AudioSource，並記錄是否屬於 Phase；StopEventSounds 在 Phase 切換只停止該階段來源，在 Action 結束及控制器解構時停止全部。

**設定與關聯**　lucian.json 的事件名稱採 Sound 加名稱，聲音是否循環由 sounds.json 定義；非循環聲交給 PlayOneShot 自行播完。

**界線與限制**　盤點修正。機制已接到正式動作事件，但目前 Sound 事件使用的動作聲沒有循環定義。它是已接入的通用分支，不能推導現有招式已有一種循環聲演出。

**主要實作**　[LucianAction_AnimationEvents.cpp 第 113 行](https://github.com/iqjohnking/2026-DX11-3D-SSSV2/blob/a158467b4fc2ca50f66253de83daeb976f22a2fc/Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp#L113)。

