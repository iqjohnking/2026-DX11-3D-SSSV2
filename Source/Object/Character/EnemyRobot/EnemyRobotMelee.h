#pragma once

#include "Audio/AudioSource.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.h"
#include <array>
#include <cstddef>
#include <vector>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.h"
#include "Object/Character/HitTargetRecord.h"

class GroundAttackWarning;

// 標的へ近づく近戦ロボット。設定ファイルは assets/settings/enemy_robot.json。
class EnemyRobotMelee final : public EnemyRobotBase
{
public:
    EnemyRobotMelee(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles);

    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    const EnemyRobotElectricAttackSettings& GetElectricAttackSettings() const { return m_ElectricAttackSettings; }
    bool Initialize(std::string& error) override;
    bool InitializeGroundWarning(std::weak_ptr<ObjectBase> owner, std::string& error);
    void IgnoreEvadedAttack(ColliderId attackId, std::uint64_t targetId) override;
    void SetActive(bool isActive) override;
    void Update(float deltaTime) override;
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const override;
    void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider) override;
    std::optional<MeleeWarning> GetMeleeWarning() const override;

protected:
    EnemyRobotMeleeActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotMeleeActionController& GetActionController() const override { return m_ActionController; }
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    bool InitializeModelEffects(const Skeleton& skeleton, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnElectricChargeStarted();
    void OnElectricDischarge();
    void OnElectricAttackEnded();
    void OnDeath() override;

private:
    friend class EnemyRobotMeleeActionController;
    EnemyRobotMeleeActionController m_ActionController;
    void UpdateElectricArcs();
    void SetElectricChargeArcsEnabled(bool isEnabled);
    EnemyRobotElectricAttackSettings m_ElectricAttackSettings;
    EnemyRobotMeleeAISettings m_AISettings;
    // 構築時に m_ActionController を借用するため、その後に宣言する。
    EnemyRobotMeleeAIController m_AIController;
    std::shared_ptr<GroundAttackWarning> m_GroundWarning;
    ParticleEmitter m_DischargeParticles;
    AudioSource m_ChargeSound;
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
    bool m_HasPlayedMeleeWarning = false;
    // 精密回避でこの放電を躱した相手。放電ごとに消す。
    HitTargetRecord m_DischargeEvadedTargets;
    bool m_HasElectricDischargeHit = false;
    // 放電前の中断時だけ充電音を止める。
    bool m_IsChargeSoundActive = false;
};
