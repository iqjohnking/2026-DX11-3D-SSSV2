#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotElectricActionController.h"
class EnemyRobotJumpKick;
class EnemyRobotMelee;
/// 攻撃として放電と跳び蹴りを受け付ける。蓄電の間は両腕の電極に火花を散らし、跳び蹴りは部品の進みに動作と移動を合わせる。
class EnemyRobotMeleeActionController final : public EnemyRobotElectricActionController
{
public:
    /// electricAttack と jumpKick は持ち主の部品を借用する。この行動より長く生存すること。
    EnemyRobotMeleeActionController(EnemyRobotMelee& character, EnemyRobotElectricAttack& electricAttack, EnemyRobotJumpKick& jumpKick);
    void Update(const StageCollisionData& collision, float deltaTime) override;
    void OnAnimationEvent(const AnimationPlaybackEvent& event) override;
    /// 跳び蹴りの行動中なら待機へ戻す。
    void CancelJumpKick();
protected:
    bool CanStartAttack(State state) const override;
    void EnterState(State state) override;
    DirectX::SimpleMath::Vector3 UpdateState(float deltaTime) override;
    void ExitState(State state) override;
    bool IsJumpRequested() const override;
    void OnChargingChanged(bool isCharging) override;
private:
    void UpdateJumpKick(float deltaTime);
    EnemyRobotMelee& m_Robot;
    EnemyRobotJumpKick& m_JumpKick;
};
