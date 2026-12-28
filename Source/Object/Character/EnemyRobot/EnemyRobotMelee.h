#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.h"
#include <array>
#include <cstddef>
#include <vector>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.h"
#include "Object/Character/EnemyRobot/Attack/EnemyRobotElectricAttack.h"

/// 標的へ近づく近戦ロボット。設定ファイルは assets/settings/enemy_robot.json。
/// 放電は EnemyRobotElectricAttack に任せ、ここは両腕の電極に散る火花だけを持つ。
class EnemyRobotMelee final : public EnemyRobotBase
{
public:
    static constexpr EnemyRobotTraits kTraits{
        .ModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_melee_electric.fbx",
        .HasElectricDischarge = true,
        .IsMelee = true,
        .HasAlertSign = true};

    explicit EnemyRobotMelee(std::weak_ptr<CharacterBase> target);
    bool IsEngaging() const override;

    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    const EnemyRobotElectricAttackSettings& GetElectricAttackSettings() const { return m_ElectricAttack.GetSettings(); }
    bool Initialize(std::string& error) override;
    bool IsJustEvadeAttackStart(ColliderId attackId) const override { return m_ElectricAttack.IsJustEvadeStart(attackId); }
    void SetActive(bool isActive) override;
    void Update(float deltaTime) override;
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const override;
    void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider) override;
    std::optional<CounterWarning> GetCounterWarning() const override { return m_ElectricAttack.GetCounterWarning(); }

protected:
    EnemyRobotMeleeActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotMeleeActionController& GetActionController() const override { return m_ActionController; }
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    bool InitializeModelEffects(const Skeleton& skeleton, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnDeath() override;

private:
    friend class EnemyRobotMeleeActionController;
    void UpdateElectricArcs();
    void SetElectricChargeArcsEnabled(bool isEnabled);
    EnemyRobotElectricAttack m_ElectricAttack;
    // m_ElectricAttack を借用するため、その後に宣言する。
    EnemyRobotMeleeActionController m_ActionController;
    EnemyRobotMeleeAISettings m_AISettings;
    // 構築時に m_ActionController を借用するため、その後に宣言する。
    EnemyRobotMeleeAIController m_AIController;
    static constexpr std::size_t kElectricArcSectionsPerRod = 4;
    static constexpr std::size_t kElectricArcsPerRod = kElectricArcSectionsPerRod * 2;
    std::array<ParticleEffect, kElectricArcsPerRod> m_LeftElectricArcs;
    std::array<ParticleEffect, kElectricArcsPerRod> m_RightElectricArcs;
    ParticleEffect m_LeftChargeArc;
    ParticleEffect m_RightChargeArc;
    std::size_t m_LeftArmBoneIndex = 0;
    std::size_t m_RightArmBoneIndex = 0;
};
