# 走路時腳被 Foot IK 拉到地面（拖地）與 SearchDown 合併

紀錄日期：2026-11-16。相關程式：`Source/Graphics/Animation/FootIK.cpp`（`FootIK::Apply`、`FootIK::FindContactSurface`）。

## 症狀

Walk 換成墊腳尖的 Catwalk 後，腳抬得很低，被 Foot IK 拉回地面，變成拖著地走。把 Foot IK 關掉則上坡時腳會陷進斜面。

## 判斷的流程

1. 在判定點（腳底取樣點）上下找地面。
2. 找到後，只有「判定點 ≤ 地面高度 + `SoleOffset` + `ContactRange`」才補正，否則不動（視為抬起的腳）。

這個條件只看高度，不分踩地腳和擺動腳。擺動腳抬得比 `ContactRange` 低，就會被一起拉下去。

## 為什麼 SearchDown 是多餘的

往下被拉的最大距離，只取決於「往下找多遠（SearchDown）」和 `ContactRange` 之中比較小的那個。`ContactRange` 設 0.01 時，SearchDown 設 0.5 完全沒有意義；`ContactRange` 比 SearchDown 大時，SearchDown 只是變成無謂的上限（Idle 的 0.75 其實只有 0.5 有效）。

所以合併成一個：

- 刪掉動畫端 `footIKMinSearchDownRange`，全域 `lucian.json` 的 `footIK.searchDown`，以及 `FootIK::Settings::SearchDown`。
- 往下找地面的下限改成 `判定點 − max(ContactRange + SoleOffset, 0)`，和補正條件同一個高度，找到的面一定符合條件。
- `searchUp`（腳陷進地面時往上找）有獨立作用，保留。
- 動畫端的值和全域值取較大者（`footIKMinContactRange`），這一點沒變：動畫端只能把範圍加大。

舊的鍵名 `searchDown`、`footIKMinSearchDownRange` 現在會因為未知鍵而載入失敗，舊的 JSON 備份要自己刪掉這兩行。

## 還沒解決的取捨

單靠一個高度範圍，下坡時要讓踩地腳碰得到地，`ContactRange` 就得夠大，但平地上的擺動腳也會落在範圍內被拉低。數字沒辦法同時滿足。Walk 目前先維持 `footIKMinContactRange: 0.00`，實際生效的是全域值（`lucian.json` 的 `footIK.contactRange`，由使用者自行調整）。

## 之後的做法（TODO）

別人的做法是以「踩地訊號」決定 IK 權重，不是只靠距離：

- 動畫曲線：每隻腳一條 0 到 1 的曲線，Animancer 範例的曲線最低只降到 0.2，不是 0。
- 用 IK 前的腳高度或速度判斷是否踩地（缺點是低於某高度的腳永遠被當成踩地，也就是現在遇到的問題）。
- 權重要平滑變化，不要 1 與 0 硬切，邊界才不會跳。

建議做法：每隻腳算「腳底離它下方地面的高度」，較低的腳視為踩地腳（權重 1），較高的腳依高度差降低權重，高到某個值就是 0，保留動畫的抬腳。這樣 `ContactRange` 可以放心加大，擺動腳也不會被壓下去。程式裡已在 `LucianAction_Locomotion.cpp` 選 Walk 步態處留下 TODO。

參考：

- Vulkan 教學 Foot Placement on Uneven Terrain：https://docs.vulkan.org/tutorial/latest/Advanced_glTF/Procedural_Animation_IK/04_foot_placement.html
- Animancer Uneven Ground 範例：https://kybernetik.com.au/animancer/docs/samples/ik/uneven-ground
- Unity 論壇 Foot IK System Without Weight Curves?：https://discussions.unity.com/t/foot-ik-system-without-weight-curves/664569
