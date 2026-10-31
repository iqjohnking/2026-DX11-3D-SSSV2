#pragma once

#include <cstdint>
#include "Collision/Collider.h"

class ObjectBase;

enum class CollisionEventType { Enter, Stay, Exit };

// 両者が採用した接触だけを通知する。優先度は大きい方を使い、高い順に処理する。
struct CollisionResponse
{
    bool IsAccepted = true;
    int Priority = 0;
};

// 判定・通知中だけ有効な参照。形状は収集時の写しで、Other の状態は通知中に変わり得る。
// Exit では削除済みの相手が Other == nullptr になる。
// 相手の識別には OtherObjectId、Collider の識別には各 Id を使う。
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
};
