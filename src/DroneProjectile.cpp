#include "DroneProjectile.h"

void DroneProjectile::Draw()
{
    // 未実装。弾の外見を自身の Transform に合わせて描画する。
}

void DroneProjectile::OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
{
    (void)other;
    (void)ownCollider;
    (void)otherCollider;
    // 未実装。命中対象を確認し、ダメージと弾の削除要求を処理する。
    // 対象の所有権は取得しない。
}
