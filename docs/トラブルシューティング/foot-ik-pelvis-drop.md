# Foot IK：腳懸空與走路拖地

紀錄日期：2026-11-13。相關程式：`Source/Graphics/Animation/FootIK.cpp`（`FootIK::LowerPelvisToReach`）。

## 症狀

主角站在建築屋頂邊緣那一圈凸起（0.5 倍建築中約高 0.3、寬 0.2）上時，一隻腳踩在邊緣上，另一隻腳應該踩到內側較低的地板，卻懸在半空。

## 一開始以為的原因（不是）

以為是 Foot IK 抓地的距離不夠長，想把它加長到台階的高度。實際上：

- 站立用的 Idle、CombatIdle 在 `assets/settings/lucian_animations.json` 已經把 `footIKMinContactRange` 設成 0.75，比 0.3 大，已經找得到下面的地板（舊的 `searchDown` 已合併進接地範圍，見下方「走路拖地」）。
- 如果把所有動畫共用的 `footIK.contactRange`（目前 `lucian.json` 為 0.01）加大到 0.3，走路和跑步時離地 0.3 以內的腳都會被拉回地面，跑步動畫會像腳黏在地上。不要這樣改。

## 真正的原因

角色的碰撞體站上邊緣後，整個身體跟著抬高 0.3。另一隻腳要往下伸 0.3 才碰得到地板，但站立時腿幾乎已經是直的，伸不了那麼多。

原本的 Foot IK 只會彎膝蓋把腳抬高，不會壓低腰部，所以「腳往上踩」可以，「腳往下踩」做不到。

## 解法：腰部下沉

`FootIK::Apply` 的流程：

1. 用動畫原本的姿勢，對兩隻腳各找一次腳下的地面。這個結果之後壓腰和處理兩隻腳都共用，不會重查。
2. `LowerPelvisToReach`：用和 `ApplyLeg` 相同的 `GetFootTarget` 算出腳的目標位置，再算這隻腳最低能到哪裡（大腿長 + 小腿長的 98%）。目標比這個更低時，差多少就是腰要下沉的目標量。
3. 兩隻腳取較大的目標量，以 `maxPelvisDrop` 為上限。實際下沉量以 `pelvisDropRatePerSecond` 的速度慢慢追上目標，再把腰以下整串骨頭（上半身和兩隻腳）一起往下移。
4. 之後照原本的流程處理兩隻腳：低的那隻踩到地板，高的那隻彎膝蓋。

重點：

- **只在伸直也碰不到時才壓腰。** 平地站立、走路時腳都碰得到，腰不會動，原本的動作不受影響。
- 抬在空中的腳（跑步中的遊腳）會被 `contactRange` 排除，不參與計算，所以跑步時腰不會亂晃。
- 只算到腳長的 98%，讓膝蓋保留一點彎度。腳完全打直時 IK 會卡在上限，膝蓋會一彎一直地跳。
- 下沉量有平滑，所以站在邊緣附近、腳在「踩邊緣」和「踩地板」之間切換時，身體不會上下彈；耳朵和裙子的彈簧也不會被甩。
- 跳躍等不用 IK 的期間，下沉量會歸零，落地時從 0 開始追。瞬間移動或初期化時（時間為 0）維持目前的下沉量。
- 腰是「左右大腿共同的父骨頭」。如果模型左右大腿的父骨頭不同，就不會壓腰。

## 設定

| 位置 | 鍵 | 目前值 | 說明 |
| --- | --- | --- | --- |
| `assets/settings/lucian.json` | `footIK.maxPelvisDrop` | 0.3 | 腰最多下沉多少（世界單位）。0 等於關閉。 |
| `assets/settings/lucian.json` | `footIK.pelvisDropRatePerSecond` | 12.0 | 下沉量追上目標的速度，越大越快。0 是每幀直接套用目標（不平滑）。 |
| F3 → Lucian 設定 → Foot IK | Max pelvis drop、Pelvis drop rate /s | 同上 | 可即時調整。 |

0.3 是配合可跨高度 `CharacterMovementComponent::kMaxStepHeight`（`CharacterMovementComponent.h`，目前 0.3）設定的：能直接踏上去的段差，腳也要能踩回下面。之後改可跨高度時，這裡也一起調。

## 怎麼確認

按 F2 顯示 Foot IK 的探測線（畫的是壓腰前、動畫原本姿勢的判定）：

- 綠色：已經貼到地面。
- 橘色：有找到地面，但腳太高所以不去抓（被當成抬起的腳）。
- 紅色：腳下沒有地面。

站在邊緣上時，懸空的那隻腳如果是綠色卻沒踩到地板，就是腳伸不夠長；確認 `maxPelvisDrop` 是否夠大。踏上去的瞬間腳短暫懸空、再慢慢踩到，是平滑造成的；嫌慢就調高 `pelvisDropRatePerSecond`。

## 已知限制

- 平滑會讓腳在剛踏上段差的幾幀內還沒完全踩到地板（速度 12 時約 0.2 秒追上大半）。
- 劍、子機、受擊範圍都跟著手或身體的骨頭位置，腰下沉時會一起往下，這是正常的。
- 腳往橫向離太遠時，壓腰也碰不到，就不壓腰，維持腳伸直的樣子。

## 走路拖地

紀錄日期：2026-11-16。Walk 的腳抬得低時，即使是擺動腳，也可能落在接地範圍內而被拉回地面；關閉 IK 則上坡時可能陷入斜面。`FootIK::Apply`／`FindContactSurface` 依腳底判定點與地面的高度差判斷，不能單靠高度區分踩地腳和擺動腳。

`contactRange` 決定腳往下可補正的距離，動畫的 `footIKMinContactRange` 可將全域範圍加大；`searchUp` 則負責向上找地面。範圍調大有助下坡貼地，但也更容易拖地。Walk 的動畫下限曾設為 0，實際調整以目前 JSON 為準。

舊版的全域 `footIK.searchDown` 和動畫 `footIKMinSearchDownRange` 已合併至接地範圍；舊 JSON 若仍含這些鍵，會因未知鍵而讀取失敗。

### 待評估的改善

可評估以每隻腳的踩地權重（動畫曲線或高度／速度估計）搭配平滑變化，讓擺動腳保留動畫高度。這是當時的提案，不代表已實作或驗證。參考 [Vulkan Foot Placement](https://docs.vulkan.org/tutorial/latest/Advanced_glTF/Procedural_Animation_IK/04_foot_placement.html)、[Animancer Uneven Ground](https://kybernetik.com.au/animancer/docs/samples/ik/uneven-ground) 和 [Unity 討論](https://discussions.unity.com/t/foot-ik-system-without-weight-curves/664569)。
