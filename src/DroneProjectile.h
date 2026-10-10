#pragma once

#include "ProjectileBase.h"

// LucianDrone が発射する具体的な弾。発射後はシーンの集合が所有する。
// 射手や Drone のポインターを保持せず、Lucian の破棄後も独立して存在できる。
class DroneProjectile final : public ProjectileBase
{
public:
    void Draw() override;
    void OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider) override;
};
