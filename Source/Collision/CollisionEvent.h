#pragma once

#include <cstdint>
#include "Collision/Collider.h"

class ObjectBase;

/// 前回と今回の採用済み接触を比較した通知の種類。
enum class CollisionEventType { Enter, Stay, Exit };

/// Enter と Stay は両者が採用した場合に通知する。優先度は両者のうち大きい方を使う。
/// Exit はこの採否の対象外で、Enter と Stay より先に通知する。
struct CollisionResponse
{
    bool IsAccepted = true;
    int Priority = 0;
};

/// 判定・通知中だけ有効な参照。形状は収集時の写しで、Other の状態は通知中に変わり得る。
/// Exit では削除済みの相手が Other == nullptr になる。
/// 相手の識別には OtherObjectId、Collider の識別には各 Id を使う。
struct CollisionEvent
{
    ObjectBase* Other;
    std::uint64_t OtherObjectId;
    ColliderId OwnColliderId;
    ColliderId OtherColliderId;
    const Collider& OwnCollider;
    const Collider& OtherCollider;
    CollisionEventType Type = CollisionEventType::Enter;
    float HitT = 1.0f; // 移動区間の命中位置。通常の重なりは 1。
    DirectX::SimpleMath::Vector3 SweepMove{}; // 弾が今回動いた向きと距離。通常の重なりは 0。
};
