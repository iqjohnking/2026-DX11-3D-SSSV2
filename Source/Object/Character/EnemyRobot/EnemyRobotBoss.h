#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotBossActionController.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotBossAIController.h"
#include "Object/Character/EnemyRobot/Attack/EnemyRobotElectricAttack.h"
#include "Object/Character/EnemyRobot/Attack/EnemyRobotShooting.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

class BulletManager;

/// 王。遠距離ロボットの機体を設定の色と大きさで描き、遠くの標的へは両腕から同時に弾のパターンを撃ち、近くでは放電する。
/// 設定ファイルは assets/settings/enemy_robot_boss.json。弾は BulletManager が所有する。
class EnemyRobotBoss final : public EnemyRobotBase
{
public:
    static constexpr EnemyRobotTraits kTraits{
        .ModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_ranged.fbx",
        .HasElectricDischarge = true};

    /// bullets は同じ世界の弾。世界はこのロボットより長く生きる。
    EnemyRobotBoss(std::weak_ptr<CharacterBase> target, BulletManager& bullets);

    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    const EnemyRobotElectricAttackSettings& GetElectricAttackSettings() const { return m_ElectricAttack.GetSettings(); }
    const EnemyRobotBossSettings& GetBossSettings() const { return m_BossSettings; }
    bool Initialize(std::string& error) override;
    void SetActive(bool isActive) override;
    void Update(float deltaTime) override;
    bool IsJustEvadeAttackStart(ColliderId attackId) const override { return m_ElectricAttack.IsJustEvadeStart(attackId); }
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const override;
    void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider) override;
    std::optional<CounterWarning> GetCounterWarning() const override { return m_ElectricAttack.GetCounterWarning(); }

protected:
    EnemyRobotBossActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotBossActionController& GetActionController() const override { return m_ActionController; }
    // 個別設定とパターンを読み、弾の外見と放電の粒子が揃っていることを確認する。
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnShootEvent() override;

private:
    void FireWave();
    // 弾を集める距離と仰角を標的へ合わせる。撃っている間の仰角は、機体の旋回と同じ速さでゆっくり追う。
    void UpdateAim(float deltaTime);
    // side は 1 と -1 が左右の腕、0 が両腕の中央。
    DirectX::SimpleMath::Vector3 GetMuzzlePosition(float side) const;
    EnemyRobotShooting m_Shooting;
    EnemyRobotElectricAttack m_ElectricAttack;
    // m_ElectricAttack を借用するため、その後に宣言する。
    EnemyRobotBossActionController m_ActionController;
    EnemyRobotBossSettings m_BossSettings;
    // 両腕の中央から見た、弾を集める点までの水平距離と仰角。
    float m_AimDistance = 0.0f;
    float m_AimPitch = 0.0f;
    // m_ActionController と m_Shooting を借用するため、その後に宣言する。
    EnemyRobotBossAIController m_AIController;
};
