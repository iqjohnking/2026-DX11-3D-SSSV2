#pragma once

#include <optional>
#include <span>

#include "Collision/StageCollisionData.h"
#include "Object/Character/CharacterWeight.h"

class CharacterBase;

/// キャラクター同士の Body の押し戻し。重なりを水平に解き、軽い方だけを退かせる。同じ重さなら半分ずつ退く。
/// 候補の収集と呼ぶ時機は CollisionSystem が決め、地形による制限と反映は各キャラクターの移動が行う。
namespace CharacterBodyPush
{
    /// 一フレームの押し戻し候補。Character は判定中だけ借用する。
    struct Body
    {
        CharacterBase* Character;
        ColliderId Id;
        Vector3 Center;
        Vector3 Start;
        float Radius;
        float Bottom;
        float Top;
        CharacterWeight Weight;
        Vector3 Offset{};
        Vector3 Correction{};
        float MaxCorrection = 0.0f;
    };

    /// 押し戻しに使える形（Capsule・Cylinder・Sphere で大きさがある）なら候補を作る。
    /// startPositionDelta はフレーム開始時の位置から今の位置を引いたもの。形の中心を移動前へ戻して Start にする。
    std::optional<Body> MakeBody(CharacterBase& character, ColliderId id, const Collider& shape, const Vector3& startPositionDelta);
    /// 生存し Collider が有効な候補だけで解き、最後に候補ごとの補正を ApplyBodyPush で反映する。
    void Resolve(std::span<Body> bodies, const StageCollisionData& stage);
}
