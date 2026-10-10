#pragma once

#include <cstdint>
#include "Collider.h"

class ObjectBase;

// 通知中だけ有効な参照。Exit では削除済みの相手が Other == nullptr になる。
// 相手の識別には OtherObjectId、Collider の識別には各 Id を使う。
struct CollisionEvent
{
    ObjectBase* Other;
    std::uint64_t OtherObjectId;
    ColliderId OwnColliderId;
    ColliderId OtherColliderId;
    const Collider& OwnCollider;
    const Collider& OtherCollider;
};
