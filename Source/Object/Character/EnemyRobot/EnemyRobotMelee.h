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

/// 標的へ近づく近戦ロボット。設定ファイルは assets/settings/enemy_robot.json。
class EnemyRobotMelee final : public EnemyRobotBase
{
public:
    explicit EnemyRobotMelee(std::weak_ptr<CharacterBase> target);
    bool IsEngaging() const override;

    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    const EnemyRobotElectricAttackSettings& GetElectricAttackSettings() const { return m_ElectricAttackSettings; }
    bool Initialize(std::string& error) override;
    void IgnoreEvadedAttack(ColliderId attackId, std::uint64_t targetId) override;
    void SetActive(bool isActive) override;
    void Update(float deltaTime) override;
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const override;
    void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider) override;
    std::optional<CounterWarning> GetCounterWarning() const override;
    /// attackId が精密回避を促す放電の攻撃判定で、放電が始まったフレームなら true。
    bool IsJustEvadeDischargeStart(ColliderId attackId) const;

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
    ParticleEffect m_DischargeParticles;
    AudioSource m_ChargeSound;
    static constexpr std::size_t kElectricArcSectionsPerRod = 4;
    static constexpr std::size_t kElectricArcsPerRod = kElectricArcSectionsPerRod * 2;
    std::array<ParticleEffect, kElectricArcsPerRod> m_LeftElectricArcs;
    std::array<ParticleEffect, kElectricArcsPerRod> m_RightElectricArcs;
    ParticleEffect m_LeftChargeArc;
    ParticleEffect m_RightChargeArc;
    std::size_t m_LeftArmBoneIndex = 0;
    std::size_t m_RightArmBoneIndex = 0;
    ColliderId m_ElectricAttackColliderId = 0;
    float m_ElectricAttackRemainingSeconds = 0.0f;
    bool m_HasPlayedCounterWarning = false;
    bool m_HasDischargedThisFrame = false;
    // 精密回避でこの放電を躱した相手。放電ごとに消す。
    HitTargetRecord m_DischargeEvadedTargets;
    bool m_HasElectricDischargeHit = false;
    // 放電前の中断時だけ充電音を止める。
    bool m_IsChargeSoundActive = false;
};
