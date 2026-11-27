# 第 8 章　碰撞、地形與移動解算

這裡分成四件事：幾何判定（有沒有碰到）、規則採否（要不要算）、通知（告訴誰）、角色移動（怎麼被地形擋住）。扣血與精準迴避是角色自己的規則，不寫在通用碰撞裡。

## 8.1 碰撞形狀與用途分類

碰撞體有線段、平面、球、膠囊、直立圓柱、AABB、OBB、斜坡、四邊形、高度場十種形狀。每個碰撞體另外標記用途：Body（身體）、Hurt（受傷）、Attack（攻擊）、Stage（地形）、Sensor（感測）。只有「Body 對 Body」、「Attack 對 Hurt」與感測類才會產生接觸。

- **使用技巧**：形狀與用途分開（同一個膠囊可以是身體也可以是攻擊）；**Bounding Box（AABB／OBB）**用於平台、建築與 Area 範圍；配對判定依形狀 enum 排序後分派，正反順序共用同一個函式。
- **限制**：不是所有形狀都能互相判定，支援的配對如下（反向亦同）：

| 形狀 | 可配對 |
| --- | --- |
| Segment | Plane、Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad、Heightfield |
| Plane | Sphere、Capsule、AABB、OBB |
| Sphere | Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad、Heightfield |
| Capsule | Capsule、Cylinder、AABB、OBB、Ramp、Quad、Heightfield |
| Cylinder／AABB／OBB | 只和同類 |

- **實作**：[Collider.h](../../../Source/Collision/Collider.h)、[Collider.cpp](../../../Source/Collision/Collider.cpp)、[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.2 接觸的收集、採否與通知

每幀先收集所有幾何接觸，再讓雙方物件各自決定是否接受與優先度，最後才依序通知。同一對碰撞體會區分剛接觸、持續接觸與離開。另有主動查詢「這個形狀現在碰到哪些物件」的 Overlap 介面。

- **使用技巧**：先複製形狀快照再判定（回呼中改動物件不會影響同一幀的其他結果）；兩階段處理（ResolveCollisions 決定採否 → 再 Notify）；Enter／Stay／Exit 靠比對上一幀的接觸對得出。
- **限制**：沒有空間分割加速（逐一比對）。Overlap 目前沒有遊戲端呼叫。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.3 對地形的射線查詢

問「這條線段最先撞到地形的哪裡」。用在子彈被牆擋住、近戰隔牆檢查、無人機發射口防隔牆、精準反擊的目標篩選。

- **使用技巧**：**射線（線段）檢測** `RaycastStage`——對地形的 Quad、OBB、AABB、圓柱、斜坡、高度場逐一求交，回傳最小的交點比例 `hitT`；地形碰撞體在每幀開始時快取一次。
- **限制**：線段沒有厚度。鏡頭避障用的是另一個會讀物件開關的版本（見 4.4）。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.4 子彈的路徑判定

子彈不是只看當下位置，而是把這一幀走過的整段路徑拿來判定，高速子彈不會穿過角色。如果路徑上先碰到牆，牆後的角色不會受傷；一幀穿過多個角色時只打中最近的那一個。

- **使用技巧**：**Sweep（連續碰撞檢測）**——把目標形狀的半徑加上子彈半徑，再用「線段對球／膠囊／圓柱」求交點比例；地形交點與角色交點用同一條路徑的比例比較先後；先讓各目標決定是否接受命中，再選最近的有效目標。
- **限制**：目標用的是當幀最終位置，不計目標自己的移動。沒有貫穿彈設定。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)、[CollisionSystem.h](../../../Source/Collision/CollisionSystem.h)

## 8.5 角色之間的推擠

玩家與敵人不會互相穿過，重疊時會被推開，推開的位移仍受地形限制。

- **使用技巧**：沿 X 軸排序先篩掉不可能重疊的組合（Sweep and Prune 的簡化版）；高度重疊加水平圓的距離判定；最多迭代 8 次；修正量依 `bodyPushWeight` 比例分配。
- **設定**：各角色 `movement.bodyPushWeight`。
- **限制**：公式是權重越大分到的位移越多，但編輯器提示寫的是「越大越不容易被推」，兩者不一致，尚未在遊戲內確認。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)、[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

## 8.6 角色的移動解算

角色是一個膠囊。水平方向撞牆會沿牆滑行，矮台階（0.3 以內）自動跨上去；垂直方向有重力、落地與撞天花板；可走的斜坡會貼著走，太陡的斜坡會滑下來。

- **使用技巧**：Kinematic Character Controller（不是剛體物理）；滑牆是把速度減去朝牆法線的分量；Step Up 是先試著抬高再檢查側壁與頭頂空間；斜坡依法線角度分成可走（約 45° 內）與陡坡（約 50° 以上滑落）；**子步（Substep）**——每幀以 1/120 秒為上限拆成多步計算，單幀時間上限 0.25 秒，降低穿牆機率。
- **設定**：各角色 `movement.gravity`；台階高度、斜坡角度、子步長度是程式常數。
- **限制**：地形只支援 8.1 的幾何形狀，沒有任意三角網格碰撞。
- **實作**：[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

## 8.7 崖邊限制與表面查詢

指定的動作（例如旋轉攻擊）不會把角色推下懸崖。另外有一個共用的「某個位置下方的地面高度與法線」查詢。

- **使用技巧**：崖邊限制是走完一小步後往前再探一點，沒有地面就撤銷這一步；表面查詢 `FindSurface` 由角色接地、Foot IK、著地點提示、近戰 AI 探路共用，建築的盒與斜坡會先轉成同一組地形資料。
- **設定**：動作 Phase 的 `allowLedgeFall`；建築碰撞在 [building_colliders.json](../../../assets/settings/building_colliders.json)。
- **實作**：[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)、[EnvironmentSurfaceQuery.cpp](../../../Source/Collision/EnvironmentSurfaceQuery.cpp)

## 8.8 DesertStage 高度圖地形

DesertStage 的 StageGround 讀取 16 位元灰階 PNG。每個像素對應一個頂點，灰階正規化後乘上地形的高度倍率。129 × 129 個頂點組成 128 × 128 格，每格切成兩個三角形。地圖每邊 160 個世界單位，格距為 1.25。地形網格與碰撞使用同一份高度資料，碰撞會依與繪製相同的對角線選三角形，再用三角形平面算接地高度。 [高度圖](../../../assets/texture/terrain/desert_height_dune_layers.png) · [網格](../../../Source/Graphics/Model/HeightfieldMesh.cpp) · [高度場碰撞](../../../Source/Collision/HeightfieldCollider.cpp)

生成高度圖時，中央保留一塊平坦的戰鬥區。兩道沙丘的中心、寬度和高度錯開，正面外圈也降低並延後開始上升，讓稜線之間以及後一道稜線與外圈之間有谷地。三條取樣剖面已量到前後峰與谷地，三角面最大坡度約 34.8°。 [生成程式](../../../tools/generate_desert_heightmap.py) · [問題排查與驗證紀錄](../../トラブルシューティング/desert-dune-depth.md)

Debug 版可用 F2 切換碰撞格線。圖上的灰線是外周與每隔 8 格抽出的碰撞格線，顯示間距約 10 個世界單位。除錯線投影到畫面後疊在場景上，因此後坡的格線也可能出現在前坡上方。 [格線繪製](../../../Source/Tools/Debug/Gizmos/CollisionDebugDrawer.cpp) · [畫面疊線](../../../Source/Tools/Debug/Gizmos/GizmoDrawer.cpp)

高度場的線段查詢沿格線及每格對角線依序檢查三角面，回傳最先進入地面的線段比例，供子彈與鏡頭避障使用。角色接地使用相同高度資料；目前高度場不區分陡坡牆面與可行走坡面。沙漠地圖邊緣的出界處理尚待完成。 [高度場碰撞](../../../Source/Collision/HeightfieldCollider.cpp) · [角色移動](../../../Source/Object/Character/CharacterMovementComponent.cpp)
