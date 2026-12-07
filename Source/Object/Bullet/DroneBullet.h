#pragma once

#include <memory>
#include "Camera/CameraInteractionState.h"
#include "Object/Character/CharacterFaction.h"
#include "Object/Bullet/BulletBase.h"

class ParticleEffect;
class StaticModel;
class Shader;

/// LucianDrone の球形弾。発射後は ObjectManager が所有し、射手の寿命に依存しない。
class DroneBullet final : public BulletBase
{
public:
    DroneBullet(std::shared_ptr<const StaticModel> model, std::shared_ptr<const Shader> shader,
        float radius, const AttackSettings& attack, const CameraInteractionSettings& cameraInteraction,
        CharacterFaction faction, std::shared_ptr<ParticleEffect> hitEffect);
    void Fire(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& velocity,
        float lifetimeSeconds);
    void Update(float deltaTime) override;
    void Draw() override;
    /// 発射元から受け取ったカメラ設定と不透明度を返す。通常の子機弾は距離フェードを使い、避障と遮蔽は無効。
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }

private:
    float GetWorldRadius() const;
    void OnTransformApplied() override;
    // direction は効果の局所 +X を向ける正規化済みの向き。inheritedVelocity は各層の inheritVelocity の割合で粒子の初速へ足す。
    void EmitHitEffect(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& direction,
        const DirectX::SimpleMath::Vector3& inheritedVelocity);

    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    // 子機と共有する命中効果の発射元。設定が空なら nullptr。
    std::shared_ptr<ParticleEffect> m_HitEffect;
    float m_Radius = 0.0f;
    AttackSettings m_Attack{};
    // 発射者の所属。敵対する所属の Hurt にだけ当たる。
    CharacterFaction m_Faction = CharacterFaction::Neutral;
    ColliderId m_AttackColliderId = 0;
    // 同じフレームで地形にも当たったとき、命中効果を二重に出さないための記録。
    bool m_IsCharacterHit = false;
    CameraInteractionState m_CameraInteraction;
};
