#pragma once

#include <memory>
#include "Camera/CameraInteractionState.h"
#include "Object/Projectile/ProjectileBase.h"

class CharacterBase;
class ObjectManager;
class StaticModel;
class Shader;

// LucianDrone の球形弾。発射後は ObjectManager が所有し、射手の寿命に依存しない。
class DroneProjectile final : public ProjectileBase
{
public:
    DroneProjectile(std::shared_ptr<const StaticModel> model, std::shared_ptr<const Shader> shader,
        float radius, const AttackSettings& attack, const CameraInteractionSettings& cameraInteraction);
    void Fire(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& velocity,
        float lifetimeSeconds);
    void Update(float deltaTime) override;
    void Draw() override;
    // 弾はカメラの避障・遮蔽・距離フェードの対象にできる。設定は発射元の無人機から受け取る。
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }
    // 中央照準用に現在の敵の Hurt 円柱を検索する。実際の弾は CollisionSystem の移動判定を使う。
    static CharacterBase* FindEnemyOnSegment(const ObjectManager& objects, const Segment& segment,
        float radius, float& outHitT);

private:
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    float m_Radius = 0.0f;
    AttackSettings m_Attack{};
    ColliderId m_AttackColliderId = 0;
    CameraInteractionState m_CameraInteraction;
};
