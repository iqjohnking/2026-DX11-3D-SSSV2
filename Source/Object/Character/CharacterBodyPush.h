#pragma once

#include <cstdint>
#include <unordered_map>

#include <SimpleMath.h>

class CollisionSystem;
class ObjectManager;

/// キャラクター同士の Body の押し戻し。重なりを水平に解き、軽い方だけを退かせる。同じ重さなら半分ずつ退く。
/// 呼ぶ時機は Game が決め、地形による制限と反映は各キャラクターの移動が行う。
class CharacterBodyPush final
{
public:
    /// 全オブジェクトの移動前に呼び、生存キャラクターの位置を覚える。完全に重なった時の方向と、すれ違った移動の検出に使う。
    void BeginFrame(const ObjectManager& objects);
    /// 衝突の通知が終わってから呼ぶ。生存キャラクターの有効な Body だけで解き、補正を一人一回だけ反映する。
    void Resolve(const ObjectManager& objects, const CollisionSystem& collision);
    void Clear() { m_StartPositions.clear(); }

private:
    // オブジェクトの ID と、フレーム開始時のワールド座標。
    std::unordered_map<std::uint64_t, DirectX::SimpleMath::Vector3> m_StartPositions;
};
