#pragma once

#include "ObjectBase.h"

// 弾やミサイルなどの投射物が共用する抽象基底。
// 移動と寿命の共通処理はここへ追加し、外見と命中時の反応は派生物件が決める。
// 命中通知には ObjectBase::OnCollision を使い、対象の所有権は持たない。
class ProjectileBase : public ObjectBase
{
public:
    // 未実装。移動、Collider の更新、寿命の減算をここへ追加する。
    void Update(float deltaTime) override;
    void Draw() override = 0;
    bool CastsShadow() const override { return false; }

protected:
    ProjectileBase() = default;
    // 寿命や命中による削除は GameObjectCollection::Remove に依頼する。
    // 更新・衝突通知の途中で物件を直接破棄しない。
};
