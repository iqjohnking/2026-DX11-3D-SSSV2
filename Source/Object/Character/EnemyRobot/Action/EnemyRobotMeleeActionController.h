#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
class EnemyRobotMelee;
/// 専用の攻撃処理だけを持ち、移動・被弾・死亡は共通層に任せる。
class EnemyRobotMeleeActionController final : public EnemyRobotActionControllerBase
{
public:
    explicit EnemyRobotMeleeActionController(EnemyRobotMelee& character);
    std::optional<float> GetElectricChargeProgress() const;
    /// 放電の命中（Discharge イベント）までの残り秒数。放電後・攻撃外は値なし。
    std::optional<float> GetSecondsUntilDischarge() const;
    void CancelElectricAttack();
    void Update(const StageCollisionData& collision, float deltaTime) override;
    void OnAnimationEvent(const AnimationPlaybackEvent& event) override;
protected:
    bool CanStartAttack(State state) const override;
    void EnterState(State state) override;
    void ExitState(State state) override;
private:
    EnemyRobotMelee& m_Robot;
    void UpdateElectricAttack(float deltaTime);
    float m_ElectricChargeRemainingSeconds = 0.0f;
    float m_ElectricRecoveryRemainingSeconds = 0.0f;
    float m_DischargeRemainingSeconds = 0.0f;
    bool m_IsDischargeAnimationStarted = false;
    bool m_HasDischarged = false;
};
