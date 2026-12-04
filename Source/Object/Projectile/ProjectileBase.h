#pragma once

#include <SimpleMath.h>
#include "Object/ObjectBase.h"

class ObjectManager;
class CollisionSystem;

// 弾やミサイルなどの投射物が共用する抽象基底。
// 直線移動・地形との命中・寿命の共通処理を持ち、外見と命中時の反応は派生オブジェクトが決める。
// 命中通知には ObjectBase::OnCollision を使い、対象の所有権は持たない。
class ProjectileBase : public ObjectBase
{
public:
    // 速度で直線移動し、地形に当たるか寿命が尽きたら削除を依頼する。
    void Update(float deltaTime) override;
    void Draw() override = 0;
    bool IsShadowCaster() const override { return false; }

protected:
    // 削除の依頼先と地形の照合先。どちらも Game が持つ共用 Manager で、弾より長く生きる。
    ProjectileBase(ObjectManager& objects, CollisionSystem& collision) : m_Objects(objects), m_Collision(collision) {}
    ObjectManager& GetObjects() const { return m_Objects; }
    CollisionSystem& GetCollision() const { return m_Collision; }
    // 発射時の速度（ワールド単位/秒）と寿命（秒）。位置は Transform を使う。
    void Launch(const DirectX::SimpleMath::Vector3& velocity, float lifetimeSeconds);
    const DirectX::SimpleMath::Vector3& GetVelocity() const { return m_Velocity; }
    float GetRemainingSeconds() const { return m_RemainingSeconds; }
    void AdvanceLifetime(float seconds) { m_RemainingSeconds -= seconds; }
    // 寿命や命中による削除は ObjectManager::Remove に依頼する。
    // 更新・衝突通知の途中でオブジェクトを直接破棄しない。

private:
    ObjectManager& m_Objects;
    CollisionSystem& m_Collision;
    DirectX::SimpleMath::Vector3 m_Velocity{};
    float m_RemainingSeconds = 0.0f;
};
