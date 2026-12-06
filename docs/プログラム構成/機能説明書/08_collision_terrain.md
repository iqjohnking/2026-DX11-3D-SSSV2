# 第 8 章　碰撞、地形與移動解算

這裡分成四件事：幾何判定（有沒有碰到）、規則採否（要不要算）、通知（告訴誰）、角色移動（怎麼被地形擋住）。扣血與精準迴避是角色自己的規則，不寫在通用碰撞裡。

## 8.1 碰撞形狀與用途分類

`Collider` 支援七種形狀：球（Sphere）、膠囊（Capsule）、直立圓柱（Cylinder）、有向盒（OBB）、斜坡（Ramp）、四邊形（Quad）和高度場（Heightfield）。每個碰撞體以 `shape` 選擇形狀，以 `type` 標記用途。用途包含 Body（身體）、Hurtbox（受擊）、Hitbox（攻擊）、Stage（地形）和 Sensor（感測）。一般接觸流程會考慮 Body 對 Body、Hitbox 對 Hurtbox，以及含 Trigger 的配對。

平台和建築的箱形碰撞使用 OBB。沒有高度圖的 `StageGround` 使用由四個角點定義、沒有厚度的 Quad。線段、平面和 AABB 留在幾何層，分別用於射線查詢、斜坡面的定義，以及 Area 範圍等計算。編輯器直接用 AABB 畫 Area 的邊線並做選取。 [第 12 章](12_editor_debug.md#122-選取新增與擺放物件)

`IsColliding` 依形狀分派，交換兩個碰撞體的順序會使用同一種幾何判定。下表只列出幾何支援，實際通知仍由用途與接觸規則決定。

| 形狀 | 可配對（含反向） |
| --- | --- |
| Sphere | Sphere、Capsule、Cylinder、OBB、Ramp、Quad、Heightfield |
| Capsule | Capsule、Cylinder、OBB、Ramp、Quad、Heightfield |
| 其餘同形狀配對 | Cylinder 對 Cylinder、OBB 對 OBB |

- **實作**：[CollisionGeometry.h](../../../Source/Collision/CollisionGeometry.h)、[Collider.h](../../../Source/Collision/Collider.h)、[Collider.cpp](../../../Source/Collision/Collider.cpp)、[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.2 接觸的收集、採否與通知

每幀依用途篩選配對並收集接觸，再讓雙方物件各自決定是否接受與優先度，最後才依序通知。同一對碰撞體會區分剛接觸、持續接觸與離開。另有主動查詢「這個形狀現在碰到哪些物件」的 Overlap 介面。

- **使用技巧**：先保存形狀快照，讓通知回呼中的修改不影響同一幀已採用的結果。`ResolveCollisions` 決定採否，接著由 `Notify` 送出通知。Enter／Stay／Exit 依原始碰撞體 ID 比對上一幀的配對。
- **限制**：沒有空間分割加速（逐一比對）。Overlap 目前沒有遊戲端呼叫。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.3 對地形的射線查詢

問「這條線段最先撞到地形的哪裡」。用在子彈被牆擋住、近戰隔牆檢查、無人機發射口防隔牆、精準反擊的目標篩選。

- **使用技巧**：**射線（線段）檢測** `RaycastStage`——對地形的 Quad、OBB、圓柱、斜坡、高度場逐一求交，回傳最小的交點比例 `hitT`；地形碰撞體在每幀開始時快取一次。
- **限制**：線段沒有厚度。鏡頭避障用的是另一個會讀物件開關的版本（見 4.4）。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)

## 8.4 子彈的路徑判定

子彈不是只看當下位置，而是把這一幀走過的整段路徑拿來判定，高速子彈不會穿過角色。如果路徑上先碰到牆，牆後的角色不會受傷；一幀穿過多個角色時只打中最近的那一個。

- **使用技巧**：**Sweep（連續碰撞檢測）**——把目標形狀的半徑加上子彈半徑，再用「線段對球／膠囊／圓柱」求交點比例；地形交點與角色交點用同一條路徑的比例比較先後；先讓各目標決定是否接受命中，再選最近的有效目標。
- **限制**：目標用的是當幀最終位置，不計目標自己的移動。沒有貫穿彈設定。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)、[CollisionSystem.h](../../../Source/Collision/CollisionSystem.h)

## 8.5 角色之間的推擠

玩家與敵人不會互相穿過，重疊時會被推開，推開的位移仍受地形限制。

- **使用技巧**：沿 X 軸排序先篩掉不可能重疊的組合（Sweep and Prune 的簡化版）；高度重疊加水平圓的距離判定；反覆解算重疊直到分離或達到迭代上限，修正量依角色的推擠權重分配。
- **限制**：公式是權重越大分到的位移越多，但編輯器提示寫的是「越大越不容易被推」，兩者不一致，尚未在遊戲內確認。
- **實作**：[CollisionSystem.cpp](../../../Source/Collision/CollisionSystem.cpp)、[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

## 8.6 角色的移動解算

角色是一個膠囊。水平方向撞牆會沿牆滑行，矮台階自動跨上去；垂直方向有重力、落地與撞天花板；可走的斜坡會貼著走，太陡的斜坡會滑下來，也不能順著輸入往坡上走。

- **使用技巧**：使用 Kinematic Character Controller。單幀時間有上限，移動會拆成較短的子步（Substep）計算，降低穿牆機率。
- **腳底支撐**。角色在腳底高度範圍內取樣 9 點，包含中心和半徑上的 8 點。先依碰撞體檢查中心。中心命中時用該面的高度和法線。中心命中但高度超出範圍時，這個碰撞體的周圍點不提供支撐。中心下方沒有該碰撞體時，才用周圍點判斷邊緣支撐。可走面與陡坡各自累計，至少命中 3 點，或有 1 點在台階高度內，便可成為候選。
- **站立與滑落**。程式比較表面法線與正上方的夾角，依坡度門檻區分可走面和陡坡。各碰撞體給出的有效支撐中，陡坡高於可走面時進入滑落，同高時選可走面。站立探測、跨台階和崖邊預測使用同一套選面規則。空中首次進入滑落時，腳底中心須在下降的子步跨到坡面。
- **斜坡與側向移動**。角色沿坡下滑時，以進入陡坡當下的下落速率為初速，再由重力沿坡分量加速，滑速有上限。無人機緩降會限制滑移速度的下降分量。往陡坡上方移動時，腳底的陡坡查詢會限制水平位移，推回距離最多為這一步的移動距離。
- **牆與頭頂**。OBB、圓柱與 Ramp 會做側壁和頭頂接觸判定。側壁限制水平速度，頭頂以膠囊上端的球面查詢，接觸面的法線足夠朝下時停止上升。OBB 與圓柱用頭球到實際形狀的距離，避免箱角或圓柱邊緣的外擴近似被誤判成撞頭。上升中遇到側向阻擋時保持高度，跨台階時則先試抬高，再檢查側壁與頭頂空間。
- **限制**。地形支援 Quad、OBB、圓柱、Ramp 與高度場。空中的陡坡水平阻擋只查腳底中心，膠囊側面仍可能短暫貼入斜面。高度場的解埋修正只在實際的上下移動中執行。
- **實作**：[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)

## 8.7 崖邊限制與表面查詢

指定的動作（例如旋轉攻擊）不會把角色推下懸崖。另外有一個共用的「某個位置下方的地面高度與法線」查詢。

禁止掉落的動作在子步開始時若已接地，移動後會再檢查前方的可走面。前方缺少支撐且原位置有可走面時，撤銷該步。

平台、建築的子碰撞體、斜坡與高度場共用同一份地形清單。`CastDown` 和 `CastDownSamples` 回傳指定高度範圍內最先碰到的朝上表面，供 Foot IK、著地點提示與近戰 AI 探路使用。角色腳底使用 `VisitDownSampleHits` 逐一取得各碰撞體的範圍內命中，同次取樣也記錄中心下方是否有面。角色依這些結果區分中心超出高度範圍與中心已經離開形狀的情況。 [表面查詢](../../../Source/Collision/EnvironmentSurfaceQuery.cpp)

建築的箱體與斜坡先套用各自的局部 Y 軸旋轉，再隨整棟建築旋轉。角色用旋轉後的表面高度與法線判定支撐。不同子碰撞體各自提供候選，因此某一面被判為陡坡時，相鄰碰撞體仍可提供有效支撐。 [建築碰撞](../../../Source/Object/Terrain/StageBuilding.cpp)
- **實作**：[CharacterMovementComponent.cpp](../../../Source/Object/Character/CharacterMovementComponent.cpp)、[EnvironmentSurfaceQuery.cpp](../../../Source/Collision/EnvironmentSurfaceQuery.cpp)

## 8.8 DesertStage 高度圖地形

DesertStage 用多塊 StageGround 拼接地形。中央保留戰鬥區，外圈共用高度圖。每塊地形將灰階高度圖轉成網格。地形網格與碰撞使用相同的高度資料和三角形切法。 [關卡配置](../../../assets/stage/desert.json) · [中央高度圖](../../../assets/texture/terrain/desert_height_seamless_center.png) · [外圈高度圖](../../../assets/texture/terrain/desert_height_seamless_outer.png)

場景建立地形時，高度圖、基礎貼圖和尺寸相同的區塊可共用高度資料、地形網格、描畫模型與碰撞格點。各區塊各自保存位置與外觀設定。 [場景物件建立](../../../Source/Scene/Definition/SceneDefinitionApplier.cpp) · [StageGround](../../../Source/Object/Terrain/StageGround.cpp)

Debug 版可用 F2 切換碰撞格線。灰線顯示地形外周和抽樣格線。程式先將高度場切成多個區塊，略過鏡頭視錐外的區塊，再產生疊到畫面上的線段。 [格線繪製](../../../Source/Tools/Debug/Gizmos/CollisionDebugDrawer.cpp) · [畫面疊線](../../../Source/Tools/Debug/Gizmos/GizmoDrawer.cpp)

高度場的線段查詢沿格線及每格對角線依序檢查三角面，回傳最先進入地面的線段比例，供子彈與鏡頭避障使用。角色接地使用相同高度資料，並依高度場表面法線判斷可走面與陡坡。沙漠地圖邊緣的出界處理尚待完成。 [高度場碰撞](../../../Source/Collision/HeightfieldCollider.cpp) · [角色移動](../../../Source/Object/Character/CharacterMovementComponent.cpp)

## 8.9 純碰撞平台

平台設為純碰撞後，會保留移動與接地使用的 OBB，省略模型與陰影。F2 可以查看實際的碰撞體。F3 切換是否繪製時，會依新設定重建該平台。[關卡物件建立](../../../Source/Scene/Definition/SceneDefinitionApplier.cpp) · [F3 操作](12_editor_debug.md#123-inspector物件屬性)
