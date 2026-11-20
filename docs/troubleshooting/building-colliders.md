# 建築模型的碰撞框怎麼做

紀錄日期：2026-11-13。相關檔案：`assets/settings/building_colliders.json`、`Source/Object/Terrain/StageBuilding.cpp`、`Source/Object/Terrain/StageBuildingCollisionLoader.cpp`。

## 問題

建築模型（`assets/model/buildings/building_01_smooth.obj` 到 `building_11_smooth.obj`）的面數很多，不能直接拿網格當碰撞。只用一個包住整棟的大箱子又太粗：主角會站在看不見的屋頂上，也進不了門廊或走廊。

## 做法：依高度分粗細

用多個箱子（必要時加斜面）拼出建築，**越接近主角會走、會站的高度越細，越往上越粗略**。

- **下半部（細）**：地板、台階、門前的斜坡、欄杆、柱子、屋頂上那一圈凸起的邊緣。這些是主角的腳會碰到、會擋路或會站上去的地方，要貼著模型的形狀做。例如 `building_01` 的欄杆是很薄的箱子（厚約 0.2～0.26，模型單位），屋頂邊緣是寬 0.4 的長條。
- **上半部（粗）**：牆面、塔樓、屋頂以上的大體積。主角只會撞到或被擋住，也被相機用來判斷遮擋，所以用幾個大箱子包住就好。例如 `building_01` 的塔樓只用了幾個高到 25.68、35.68 的大箱子。

這樣碰撞的數量少，又能在主角實際接觸的範圍內不穿幫。

## 檔案格式

`building_colliders.json` 的 `buildings.building_01` 等，是該棟的形狀陣列，座標都是**模型空間**：

- 箱子：`{"min": [x, y, z], "max": [x, y, z]}`，可加 `"yawDegrees"` 繞鉛直軸轉。
- 斜面：`{"type": "ramp", "position": [...], "yawDegrees": ..., "width": ..., "height": ..., "bottomLength": ..., "topLength": ..., "topPosition": ...}`，定義和 `StageRamp` 相同，`position` 是底面中心。

注意事項：

- 模型經 Assimp 的 `aiProcess_ConvertToLeftHanded` 匯入，**JSON 的 z 是 OBJ 檔裡 z 的相反數**。從 OBJ 頂點推算座標時要把 z 取負號。
- 建築只能繞 Y 軸轉（場景讀檔時就會拒絕其他旋轉），碰撞也是以這個前提計算的。
- 新增建築時預設縮放 0.5（`SceneEditor::CreateObjectDefinition`），所以**模型單位的 1 在遊戲裡是 0.5**。調高度時請記得換算。

## 手修的流程

1. 按 F2 顯示碰撞框。建築的每個框會標示「建築編號-第幾個」，例如 `1-34` 就是 `building_01` 陣列中的第 34 個（從 1 開始數）。
2. 在 `building_colliders.json` 找到那一行修改。
3. 重新載入關卡就會套用。每棟建築初始化時都會重讀這個檔，所以不需要重開遊戲。

刪除或插入陣列中間的項目，**後面的編號會跟著位移**。新增的框建議接在陣列最後面，讓既有的編號不變。

## 從模型自動找出細部形狀

手量太花時間時，可以直接讀 OBJ 找出特定形狀。`building_01` 的屋頂邊緣（2026-11-13 加的 `1-43` 到 `1-66`）就是這樣做的：

1. 讀出所有頂點與面，z 取負號。
2. 找出「所有頂點高度相同」的水平面，並篩選寬度剛好 0.4、而且正下方 0.6 有屋頂面的長條，這些就是邊緣的頂面。
3. 同高度、同方向、同寬度且相連的長條合併成一段，每段做成一個從屋頂到邊緣頂端的箱子。

同樣的方法也可以用來檢查碰撞框高度是否和模型一致：取箱子的 xz 範圍，看範圍內網格的最高點。例如欄杆網格最高到 3.711，碰撞框目前是 3.522。

## 和移動設定的關係

- 主角能自動跨上的段差是 `CharacterMovementComponent::kMaxStepHeight`（`CharacterMovementComponent.h`），目前是 0.3，剛好是 0.5 倍建築屋頂邊緣的高度。比這個高的細部就需要跳上去。
- 站在邊緣上時，另一隻腳要能踩回下面，所以 Foot IK 的腰部下沉上限也設成 0.3，詳見 `foot-ik-pelvis-drop.md`。
