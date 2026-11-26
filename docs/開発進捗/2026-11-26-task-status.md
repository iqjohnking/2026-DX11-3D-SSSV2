# 工作狀態紀錄（2026-11-26）

本文件記錄 2026-11-24 到 2026-11-26 的一段對話裡，談到的工作和它們目前的狀態。依據是當時的程式碼和遊戲內確認的結果；之後若有修改，請以實際程式為準。

相關 commit：

- `0928207`：Lucian 資料讀取器 `DecodeCharacter` 拆成各區塊的 `Read*` 函式（此 commit 也包含其他修改）
- `866dcd8`：攻擊 A／B／C 的閃避、跳躍取消，反擊刀痕，命中火花與 `inheritVelocity`

## 一、工作清單

| 工作 | 狀態 | 說明 |
|---|---|---|
| 閃避、跳躍可以取消攻擊 A／B／C | ✅ 完成 | 已 commit（`866dcd8`）。整個動作期間都能取消 |
| 強攻擊改為向前移動一段距離並攻擊 | ❓ 待確認 | `HeavyAttack` 的 Main 有 `forwardDistance: 1.0`，但這是 2026-10-30 的舊設定。若要明顯往前衝，尚未處理 |
| 特殊反擊打中敵人時要有刀痕特效 | ✅ 完成 | 已 commit（`866dcd8`）。刀痕角度隨機 |
| 機器人被打中的位置要有火花特效 | 🟡 大致完成 | 已 commit（`866dcd8`）。效果已在遊戲中確認；但出生點在模型內側的問題尚未處理（見第三節） |
| 鎖定時的自動方向補正 | ✅ 完成 | commit `57913ea`。鎖定中，地面 A／B／C 和地面、空中強攻擊會轉向近距離的敵人；空中輕攻擊不在範圍內 |
| 安排場地 | ❓ 未知 | 這段對話沒有處理；從程式碼看不出進度 |
| UI 介面更新 | ❓ 進行中？ | 這段對話沒有處理；工作區有未 commit 的暫停選單、解析度、ui_text 修改 |

## 二、已完成的內容

### 1. 攻擊的閃避、跳躍取消

- 位置：`assets/settings/lucian.json` 中 AttackA／AttackB／AttackC 的 `transitions`。
- DashForward／DashBackward／JumpStart 三條規則都改成 `startActionRatio: 0.0` 到 `endActionRatio: 1.0`。原本 A、B 只有收刀時能取消，C 只有最後 20%。
- 這三條排在連段規則上面，所以同時輸入時優先。
- 要改成「判定結束後才能取消」之類的時機，只要調 `startActionRatio`，不用改程式。

### 2. 特殊反擊的刀痕

- 位置：`LucianCharacter::OnCollision` 的 `isJustEvadeArea` 分支。
- 反擊的範圍判定打中敵人時，也會出 `SwordHit` 特效。原本只有劍的判定打中才會出。
- 反擊沒有實際揮劍，所以刀痕方向先取「主役到敵人連線」的垂直方向，再以該連線為軸隨機旋轉 0～360°。

### 3. 劍命中的火花

- `particles.json` 的 `effects.SwordHit` 現在是 `SwordHitSlash`（斬痕）和 `SwordHitSparks`（火花）兩層。
- 貼圖 `assets/texture/particle/spark_streak.png` 是用程式自己產生的 64×8 細長亮線：中心 2 像素實心，邊緣只有 1 像素抗鋸齒。沒有使用任何參考圖的內容。
- 火花的動態：出生時速度快，用 `velocityStretch` 拉成線；`drag` 7 讓它快速減速，變成短點；顏色從白黃轉橘，然後淡出。數量 20，主要朝揮劍方向和上方噴出。
- 試過但放棄的做法：
  - 用 `explosion_sheet` 做命中閃光：使用者表示「不應該爆炸」，已刪除。
  - 讓粒子顏色超過 1 來觸發 bloom：使用者不要，已還原。
  - 把出生點推到受擊膠囊的表面：膠囊比外觀模型細，推出去還是在模型裡，已還原。

### 4. 火花跟著被擊退的敵人飛（inheritVelocity）

- 粒子層新增設定 `inheritVelocity`，預設是 0。發射時，發射器的速度乘上這個比例後加進粒子初速。
- 劍命中時，把敵人當下的擊退速度（`CharacterMovementComponent::GetKnockbackVelocity()`）交給發射器。`SwordHitSparks` 設為 1.0，斬痕不設定，所以斬痕會留在原地。
- 輕攻擊不會擊退敵人，所以火花會留在原地。
- 粒子編輯器沒有開放這個欄位的控件，但存檔時會寫回。

### 5. 程式碼整理

- `LucianDataLoader.cpp` 的 `DecodeCharacter` 從 430 行拆成 `ReadMovement`、`ReadFootIK`、`ReadDrone` 等區塊函式，行為不變。
- 對命中特效相關修改做了 code review 和 ponytail 檢查，已修正這些格式和可讀性問題：return 接三元運算子、單行 if、static 變數命名、速度設定和發射分在兩處、註解過期。

## 三、尚未完成或刻意延後的工作

### 1. 命中特效的出生點在模型內側（使用者決定先不做）

- 現況：劍命中時，位置是劍身和受擊膠囊軸心最接近兩點的中間；反擊命中時，位置是受擊判定的中心。兩者都在機器人模型裡面，正常視角下火花會被擋住（用 F1 暫停後移動鏡頭才看得清楚）。
- 候選方案：
  - A：出生點沿著「命中點到鏡頭」的方向拉出固定距離，距離放進 JSON（推薦）
  - B：推到判定表面，再多加一段餘量
  - C：火花不做深度測試，永遠畫在最上層
- 處理時，反擊那條路徑（圓柱判定，只能用中心）要一起考慮。

### 2. 機器人被破壞的爆炸（使用者決定先不做）

- 參考連續截圖整理出的做法：白色放射狀閃光（1～2 格）→ 橘色火球序列動畫 → 淡紅色煙霧，加上藍白電弧；火花一樣是「白色長線 → 減速 → 橘色短點」，但規模更大（60～100 顆，飛散好幾公尺，停留約 1 秒）。
- 目前的 `RobotExplosion` 沒有改動。命中火花用的 `spark_streak.png` 可以共用。

### 3. 火花會穿過牆壁（已知限制）

- 敵人撞牆停住時，繼承了擊退速度的火花會繼續往牆裡飛。
- 要減輕的話，可以調低 `inheritVelocity` 或提高 `drag`，不用改程式。

### 4. 強攻擊向前移動（需要確認需求）

- 目前 `HeavyAttack` 的 Main 前進 1.0，跟 AttackA 的 1.2 差不多。
- 需要確認「向前移動一段距離」要多遠、要多快，再調 `forwardDistance` 和移動區間（`moveStartClipRatio`／`moveEndClipRatio`）。

### 5. 場地安排、UI 介面更新

- 這段對話沒有處理，進度未知。

## 四、可以參考的設定位置

| 內容 | 位置 |
|---|---|
| 動作取消、連段規則 | `assets/settings/lucian.json` 各動作的 `transitions`、最上層的 `freeTransitions` |
| 命中特效名稱 | `assets/settings/lucian.json` 的 `sword.hitEffect`（`SwordHit`） |
| 命中特效的層 | `assets/settings/particles.json` 的 `effects.SwordHit`、`layers.SwordHitSlash`、`layers.SwordHitSparks` |
| 命中特效的觸發和位置 | `LucianCharacter::OnCollision`、`LucianCharacter::EmitSwordHitEffect` |
| 鎖定時的攻擊方向補正 | `LucianActionController::BeginAction`、`lucian.json` 的 `lockOn` |
