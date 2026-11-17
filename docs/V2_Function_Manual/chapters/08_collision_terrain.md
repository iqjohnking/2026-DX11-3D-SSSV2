# 第 8 章　碰撞、地形與移動解算

對應舊版 F175–F193。這裡分成四件事：幾何判定（有沒有碰到）、規則採否（要不要算）、通知（告訴誰）、角色移動（怎麼被地形擋住）。扣血與精準迴避是角色自己的規則，不寫在通用碰撞裡。

## 8.1 碰撞形狀與用途分類（原 F175–F177）

碰撞體有九種形狀：線段、平面、球、膠囊、直立圓柱、AABB、OBB、斜坡、四邊形。每個碰撞體另外標記用途：Body（身體）、Hurt（受傷）、Attack（攻擊）、Stage（地形）、Sensor（感測）。只有「Body 對 Body」、「Attack 對 Hurt」與感測類才會產生接觸。

- **使用技巧**：形狀與用途分開（同一個膠囊可以是身體也可以是攻擊）；**Bounding Box（AABB／OBB）**用於平台、建築與 Area 範圍；配對判定依形狀 enum 排序後分派，正反順序共用同一個函式。
- **限制**：不是所有形狀都能互相判定，支援的配對如下（反向亦同）：

| 形狀 | 可配對 |
| --- | --- |
| Segment | Plane、Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Plane | Sphere、Capsule、AABB、OBB |
| Sphere | Sphere、Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Capsule | Capsule、Cylinder、AABB、OBB、Ramp、Quad |
| Cylinder／AABB／OBB | 只和同類 |

- **實作**：[Collider.h](../../../Source/Collision/Collider.h)、[Collider.cpp](../../../Source/Collision/Collider.cpp)、[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.2 接觸的收集、採否與通知（原 F178–F179、F184）

每幀先收集所有幾何接觸，再讓雙方物件各自決定是否接受與優先度，最後才依序通知。同一對碰撞體會區分剛接觸、持續接觸與離開。另有主動查詢「這個形狀現在碰到哪些物件」的 Overlap 介面。

- **使用技巧**：先複製形狀快照再判定（回呼中改動物件不會影響同一幀的其他結果）；兩階段處理（ResolveCollisions 決定採否 → 再 Notify）；Enter／Stay／Exit 靠比對上一幀的接觸對得出。
- **限制**：沒有空間分割加速（逐一比對）。Overlap 目前沒有遊戲端呼叫。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.3 對地形的射線查詢（原 F180）

問「這條線段最先撞到地形的哪裡」。用在子彈被牆擋住、近戰隔牆檢查、無人機發射口防隔牆、精準反擊的目標篩選。

- **使用技巧**：**射線（線段）檢測** `RaycastStage`——對地形的 Quad、OBB、AABB、圓柱、斜坡逐一求交，回傳最小的交點比例 `hitT`；地形碰撞體在每幀開始時快取一次。
- **限制**：線段沒有厚度。鏡頭避障用的是另一個會讀物件開關的版本（見 4.4）。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.4 子彈的路徑判定（原 F181–F183）

子彈不是只看當下位置，而是把這一幀走過的整段路徑拿來判定，高速子彈不會穿過角色。如果路徑上先碰到牆，牆後的角色不會受傷；一幀穿過多個角色時只打中最近的那一個。

- **使用技巧**：**Sweep（連續碰撞檢測）**——把目標形狀的半徑加上子彈半徑，再用「線段對球／膠囊／圓柱」求交點比例；地形交點與角色交點用同一條路徑的比例比較先後；先讓各目標決定是否接受命中，再選最近的有效目標。
- **限制**：目標用的是當幀最終位置，不計目標自己的移動。沒有貫穿彈設定。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)、[CollisionSystem.h](../../../Source/Collision/CollisionSystem.h)

## 8.5 角色之間的推擠（原 F185）

玩家與敵人不會互相穿過，重疊時會被推開，推開的位移仍受地形限制。

- **使用技巧**：沿 X 軸排序先篩掉不可能重疊的組合（Sweep and Prune 的簡化版）；高度重疊加水平圓的距離判定；最多迭代 8 次；修正量依 `bodyPushWeight` 比例分配。
- **設定**：各角色 `movement.bodyPushWeight`。
- **限制**：公式是權重越大分到的位移越多，但編輯器提示寫的是「越大越不容易被推」，兩者不一致，尚未在遊戲內確認。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)、[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

## 8.6 角色的移動解算（原 F186–F191）

角色是一個膠囊。水平方向撞牆會沿牆滑行，矮台階（0.3 以內）自動跨上去；垂直方向有重力、落地與撞天花板；可走的斜坡會貼著走，太陡的斜坡會滑下來。

- **使用技巧**：Kinematic Character Controller（不是剛體物理）；滑牆是把速度減去朝牆法線的分量；Step Up 是先試著抬高再檢查側壁與頭頂空間；斜坡依法線角度分成可走（約 45° 內）與陡坡（約 50° 以上滑落）；**子步（Substep）**——每幀以 1/120 秒為上限拆成多步計算，單幀時間上限 0.25 秒，降低穿牆機率。
- **設定**：各角色 `movement.gravity`；台階高度、斜坡角度、子步長度是程式常數。
- **限制**：地形只支援 8.1 的幾何形狀，沒有任意三角網格碰撞。
- **實作**：[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

## 8.7 崖邊限制與表面查詢（原 F192–F193）

指定的動作（例如旋轉攻擊）不會把角色推下懸崖。另外有一個共用的「某個位置下方的地面高度與法線」查詢。

- **使用技巧**：崖邊限制是走完一小步後往前再探一點，沒有地面就撤銷這一步；表面查詢 `FindSurface` 由角色接地、Foot IK、著地點提示、近戰 AI 探路共用，建築的盒與斜坡會先轉成同一組地形資料。
- **設定**：動作 Phase 的 `allowLedgeFall`；建築碰撞在 [building_colliders.json](../../../assets/settings/building_colliders.json)。
- **實作**：[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)、[EnvironmentSurfaceQuery.cpp](../../../Source/Collision/EnvironmentSurfaceQuery.cpp)
