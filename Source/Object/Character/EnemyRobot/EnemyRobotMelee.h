#pragma once

#include <array>
#include <cstddef>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.h"

class GroundAttackWarning;

// 標的へ近づく近戦ロボット。設定ファイルは assets/settings/enemy_robot.json。
class EnemyRobotMelee final : public EnemyRobotBase
{
public:
    EnemyRobotMelee(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles);

    ~EnemyRobotMelee() override;
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(std::string& error) override;
    bool InitializeGroundWarning(std::weak_ptr<ObjectBase> owner, std::string& error);
    void SetActive(bool isActive) override;
    void Update(float deltaTime) override;
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const override;
    void OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider) override;

protected:
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    bool InitializeModelEffects(const Skeleton& skeleton, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnElectricChargeStarted() override;
    void OnElectricDischarge() override;
    void OnElectricAttackEnded() override;
    void OnDeath() override;

private:
    bool ReleaseChargeSound();
    void UpdateElectricArcs();
    void SetElectricChargeArcsEnabled(bool isEnabled);
    inline static int s_ActiveChargeSoundCount = 0;
    EnemyRobotMeleeAIController m_AIController;
    std::shared_ptr<GroundAttackWarning> m_GroundWarning;
    ParticleEmitter m_DischargeParticles;
    static constexpr std::size_t kElectricArcSectionsPerRod = 4;
    static constexpr std::size_t kElectricArcsPerRod = kElectricArcSectionsPerRod * 2;
    std::array<ParticleEmitter, kElectricArcsPerRod> m_LeftElectricArcs;
    std::array<ParticleEmitter, kElectricArcsPerRod> m_RightElectricArcs;
    ParticleEmitter m_LeftChargeArc;
    ParticleEmitter m_RightChargeArc;
    std::size_t m_LeftArmBoneIndex = 0;
    std::size_t m_RightArmBoneIndex = 0;
    ColliderId m_ElectricAttackColliderId = 0;
    float m_ElectricAttackRemainingSeconds = 0.0f;
    bool m_HasElectricDischargeHit = false;
    // 蓄力中に再生した充電音が、まだ止められる状態かどうか。
    bool m_IsChargeSoundActive = false;
};
