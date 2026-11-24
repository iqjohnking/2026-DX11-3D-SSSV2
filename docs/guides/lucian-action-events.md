# Lucian 動作事件（Action Events）操作說明

在動作的某個時間點觸發效果：開關攻擊判定、播放音效、發射粒子、特殊運鏡。這份文件說明每種事件怎麼設定、什麼時候會觸發、什麼時候會停止。

2026-11-23 對照原始碼整理。特殊運鏡（`Camera:`）是同日新增的功能，建置成功，但還沒在遊戲裡全面實測。

## 設定在哪裡

| 方式 | 位置 |
| --- | --- |
| 直接改檔 | `assets/settings/lucian.json` 的 `actions.<動作名>.events`；運鏡的預設表在 `cameraShots` |
| 遊戲內編輯（只有 Debug 版） | 按 **F3** → **Lucian Editor** 視窗 → **Actions** 分頁 → 上方選動作 → **Events** 折疊區；運鏡預設表在下方的 **Camera shots** 折疊區 |

遊戲內編輯的改動只存在「編輯稿」：

- 按 **Apply** 套用到遊戲中的 Lucian。Lucian 必須活著、站在地上，套用時會中斷目前的動作。
- 按 **Save** 寫回 `lucian.json`。
- 按 **Reload saved** 放棄編輯稿，改回檔案內容。

## 一筆事件的格式

```json
{
    "name": "Sound:AttackC",
    "phase": "Fall",
    "atPhaseSeconds": 0.0
}
```

| 欄位 | 說明 |
| --- | --- |
| `name` | 事件的種類與對象，見下方「事件種類」 |
| 時間（四選一） | `atActionRatio`／`atPhaseRatio`／`atPhaseSeconds`／`atClipRatio`，見「時間基準」。只能寫一個 |
| `phase` | 以哪個階段（Phase）計時：`Main`、`Recovery`、`Rise`、`Hover`、`Fall`、`Landing`、`Charge`。用 `atActionRatio` 時**不能**寫，其他三種**必須**寫 |
| `repeat` | `once` 或 `eachLoop`。只有 `atClipRatio` 要寫，其他時間基準不能寫 |
| `offset` | 只有 `Effect:` 要寫，其他種類不能寫 |

## 時間基準

| 鍵 | 值的意思 | 限制 |
| --- | --- | --- |
| `atActionRatio` | 整個動作的進度，0～1 | 動作的**每個**階段都必須是固定長度（見下方說明） |
| `atPhaseRatio` | 指定階段的進度，0～1 | 該階段必須是固定長度 |
| `atPhaseSeconds` | 指定階段開始後的秒數（遊戲時間） | 不限階段種類。若階段用 `Time` 結束，秒數不能超過 `durationSeconds`。階段在到達該秒數前結束的話，事件不會觸發 |
| `atClipRatio` | 動畫素材本身的播放位置，0～1（以整段素材計，不受 start／hold 區間縮放） | 必須落在該階段的播放區間內（`startClipRatio`～`holdClipRatio`）。要寫 `repeat` |

**固定長度的階段**：`end` 為 `Animation`、`Time`（且 `durationSeconds` 大於 0）、`SlowMotion` 的階段。`Input`、`Grounded`、`TimeAndHold`、`Hold` 要等玩家輸入或落地，開始時不知道會多長，所以不能用比例。這類階段請改用 `atPhaseSeconds`。

**`repeat`**：
- `once`：只觸發一次。
- `eachLoop`：循環動畫每播完一圈就再觸發一次，例如跑步的腳步聲。

**觸發規則**
- 每幀檢查這一幀經過了哪些時間點，所以幀率低也不會漏掉。不同時間基準的事件，依實際經過的先後順序觸發；同一時刻的事件，依 JSON 裡的順序觸發。
- 時間值是 0 的事件在進入階段（或動作）的瞬間觸發。
- 已經經過的時間點不會補發。例如在階段中途才切進來，前面的事件就不會觸發。
- 角色死亡中、動畫預覽中（F3 的轉場預覽），事件都不會觸發。
- 事件掛在「動作時計」上，不是動畫上，所以混合到下一個動畫時的先行顯示不會誤觸發。

## 事件種類

### `HitboxOn`／`HitboxOff`：攻擊判定

開關刀身的攻擊判定（沿刀身的膠囊）。只有攻擊類動作有效，非攻擊動作的編輯器會出現警告，也不會列出這兩個選項。

- 判定的粗細與攻擊內容來自同一動作的 `attackHitboxRadius`、`attack`。
- `HitboxOn` 在 `Landing` 階段無效。地面動作在空中時也無效，只有空中動作能在空中開判定。
- 精準迴避反擊（`JustEvadeAttack`）的 `HitboxOn` 不開刀身判定，而是開以主角為中心的範圍判定。每次 `HitboxOn` 都會清掉命中紀錄，所以每一段都能再打中同一個敵人。
- 動作被中斷或落地時，判定會直接關閉，不用等 `HitboxOff`。
- 同一個動作內，同一個敵人只會被打中一次；攻擊與敵人之間有地形時不算命中。

### `Shockwave`：著地爆炸判定

在這一幀開一次範圍判定，目前用在 `AirHeavyAttack` 的 `Landing` 階段開頭。只有攻擊類動作列在編輯器選項裡，標題展示的動作不觸發。

- 範圍與攻擊內容寫在 `lucian.json` 最上層的 `airHeavyShockwave`，不是動作裡：
  - `forwardOffset`：圓心在 Lucian 前方多遠。
  - `radius`、`height`：圓柱的半徑和高度。圓柱的底面在腳的高度，往上算 `height`。
  - `attack`：傷害與擊退（欄位同其他 `attack`；`strength` 決定被擊中的反應，Medium 為中等）。
- 擊退方向是從圓心往外的水平方向。
- 每次爆炸都會清掉命中紀錄，所以劍先打中的敵人也會吃到爆炸；一次爆炸每個敵人只中一次，被地形擋住的不算。
- F2 會畫出這個圓柱，只在觸發的那一幀顯示。
- 衝擊波的畫面要另外加 `Effect:` 事件（現有 `Effect:AirHeavyShockwave`，在 `Landing` 階段開頭，`offset` 為 `[0, 0.05, -1]` 讓圓環對齊圓心）。

### `Shake`：畫面震動

不論有沒有打中，到這個時間點就震一次畫面。強度與時間用 `gameplayCamera` 設定的 `hitShake.medium`（與命中時的震動共用同一組設定），標題展示的動作不觸發。目前用在 `AirHeavyAttack` 的 `Landing` 階段開頭。

### `Sound:名稱`：音效

播放 `assets/settings/sounds.json` 裡的音效。

- 只能用 SE，不能用 BGM。
- **一次性音效**：播到結束，動作中斷也不會停。
- **循環音效**：
  - 寫了 `phase`：該階段結束就停。
  - 沒寫 `phase`：動作結束就停。
  - 循環音效只能用 `repeat: once`。
- 標題畫面的展示動作不播事件音效。

### `Effect:名稱` 與 `offset`：粒子

發射 `assets/settings/particles.json` 裡的粒子特效。

- **`offset`**：Lucian 自己的座標，前方是 **-Z**。例如 `[0, 1, -0.5]` 是腰部高度、身體前方 0.5。發射方向跟著 Lucian 的朝向。
- 特效持續期間會跟著 Lucian 移動。
- **一次性特效**：已發出的粒子會播完自己的壽命。
- **循環特效**：
  - 寫了 `phase`：該階段結束就停止發射。
  - 沒寫 `phase`：動作結束就停止發射。
  - 停止發射後，已發出的粒子仍會留到壽命結束。
  - 循環特效只能用 `repeat: once`。
- 同一動作裡同名特效寫幾次，就會預先準備幾個發射器，所以可以重疊播放。
- 死亡、勝利、標題展示重設時，會停止所有事件特效。

### `Camera:名稱`：特殊運鏡

播放 `cameraShots` 裡同名的運鏡預設，在通常的鏡頭構圖上疊加偏移。

- **套用範圍**：只在 3D 自由視角（區域鏡頭為 Orbit 模式），鎖定中也套用。2D 和固定角度的區域不套用。
- **計時**：用遊戲時間，hitstop 或慢動作時會跟著停。
- **結束**：
  - 動作結束或被中斷時，會跳過剩下的維持時間，從當下的權重開始平滑退出。
  - 階段切換**不會**中斷運鏡。
  - 新的運鏡觸發時，會從目前的權重接著混合，不會跳。
- 死亡中會繼續退出；標題展示不播運鏡。

預設表範例：

```json
"cameraShots": {
    "AirHeavyAttackRise": {
        "positionOffset": [0.0, 3.2, 0.0],
        "lookAtOffset": [0.0, 0.0, 0.0],
        "armLengthOffset": 0.0,
        "fieldOfViewOffsetDegrees": 0.0,
        "yawOffsetDegrees": 0.0,
        "pitchOffsetDegrees": 0.0,
        "blendInSeconds": 0.15,
        "holdSeconds": 0.35,
        "blendOutSeconds": 0.3
    }
}
```

九個欄位都必須寫。偏移值會先乘上當下的權重（0～1）再疊上去，權重由最後三個秒數控制。

**時間（控制權重）**

| 欄位 | 作用 |
| --- | --- |
| `blendInSeconds` | 權重從 0 升到 1 的秒數。曲線是 smoothstep（頭尾慢、中間快） |
| `holdSeconds` | 權重維持 1 的秒數。進入加維持的時間到了就開始退出 |
| `blendOutSeconds` | 權重從當下的值降到 0 的秒數，一樣是 smoothstep。填 0 會瞬間切回 |

以上面的範例來說：0～0.15 秒升上去，0.15～0.5 秒維持，0.5～0.8 秒回到原位。

**偏移（疊在通常構圖上）**

`positionOffset`、`lookAtOffset` 使用鏡頭自己的座標：x 往畫面右、y 往畫面上、z 往前（朝主角）。鏡頭往下看時，y 是「畫面的上」，會比世界的上方稍微往後傾。

| 欄位 | 作用 |
| --- | --- |
| `positionOffset` | 只移動鏡頭，看的那一點不變。往上移會自然變成低頭看主角。**不會經過避障**，在牆邊或天花板下可能穿模 |
| `lookAtOffset` | 只移動鏡頭看的那一點，鏡頭位置不動。例如 `[0, 1, 0]` 會讓主角落到畫面下方 |
| `armLengthOffset` | 鏡頭到角色的距離，負數拉近、正數拉遠。會經過避障，比 `positionOffset` 安全 |
| `fieldOfViewOffsetDegrees` | 在區域 FOV 上加減（度）。負數變窄，有拉近、壓縮的感覺；正數變廣角，速度感比較強。允許 -170～170，結果限制在 1°～179° |
| `yawOffsetDegrees` | 鏡頭繞角色水平轉。不改玩家原本的視角，結束後轉回來 |
| `pitchOffsetDegrees` | 鏡頭繞角色上下轉，正數是升高往下看。允許 -89～89，加上原本角度後限制在 ±88° |

想要「從上方看」有兩種做法：
- `positionOffset.y`：鏡頭直直往上平移，離角色變遠，不會避障。
- `pitchOffsetDegrees`：沿著以角色為中心的圓弧轉上去，距離不變，會避障。

在室內容易穿模時，用後者比較安全。

**編輯器（Camera shots 折疊區）**

| 操作 | 說明 |
| --- | --- |
| 清單 | 點一下選取預設 |
| Name ＋ Add | 新增一筆預設，預設秒數為 0.15／0.5／0.3，偏移都是 0 |
| Rename selected | 改名，所有動作裡引用舊名稱的 `Camera:` 事件會一起改 |
| Remove selected | 刪除。還有事件在使用時無法刪除，旁邊會顯示被幾個事件使用 |
| Preview | 用目前的編輯稿在遊戲鏡頭上播一次，不用先 Apply。因為沒有綁定動作，當下的動作一結束，預覽也會提早退出 |

## 常見錯誤訊息

讀檔時會指出出錯的欄位路徑，例如 `actions.AirHeavyAttack.events[0]`。

| 訊息重點 | 原因 |
| --- | --- |
| `requires exactly one of atActionRatio, ...` | 時間鍵沒寫或寫了兩個以上 |
| `.phase: must be omitted for atActionRatio and is required for other time bases.` | `phase` 與時間基準不搭 |
| `.repeat: is required only for atClipRatio` | `atClipRatio` 沒寫 `repeat`，或其他時間基準寫了 `repeat` |
| `.offset: is required for Effect events.`／`is only valid for Effect events.` | `offset` 少寫或多寫 |
| `invalid name, phase or time basis; ratios require fixed durations, ...` | 名稱前綴打錯、階段不存在、比例用在不固定長度的階段、`atClipRatio` 超出播放區間、比例大於 1 或負數 |
| `unknown Sound:...`／`action sounds must be SE; ...` | 音效名稱不存在、用了 BGM，或循環音效用了 `eachLoop` |
| `a looping effect uses repeat once.` | 循環特效用了 `eachLoop` |
| `unknown Camera:... (not in cameraShots)` | `cameraShots` 沒有這個名稱 |
| `cameraShots.<名稱>...` | 運鏡欄位缺少，或角度超出範圍 |

## 相關程式

- 事件的名稱、種類與驗證：[LucianActionSettings.cpp](../../Source/Object/Character/Lucian/Action/LucianActionSettings.cpp)
- 觸發與效果：[LucianAction_AnimationEvents.cpp](../../Source/Object/Character/Lucian/Action/LucianAction_AnimationEvents.cpp)
- 粒子的跟隨與停止、運鏡的權重：[LucianCharacter.cpp](../../Source/Object/Character/Lucian/LucianCharacter.cpp)
- 運鏡疊加到鏡頭：[GameplayCameraController.cpp](../../Source/Camera/GameplayCameraController.cpp)
- 讀檔與錯誤訊息：[LucianDataLoader.cpp](../../Source/Object/Character/Lucian/Data/LucianDataLoader.cpp)
- 編輯器：[ImGui_LucianSettings.cpp](../../Source/Tools/Editor/Character/ImGui_LucianSettings.cpp)
