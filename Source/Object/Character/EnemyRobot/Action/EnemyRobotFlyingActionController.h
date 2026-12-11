#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
class EnemyRobotFlying;
/// 浮遊型の行動。射撃に加え、地形から一定の高さを保つ上下移動、目的地手前の減速、着地を待たない被弾からの復帰を持つ。
class EnemyRobotFlyingActionController final : public EnemyRobotActionControllerBase
{
public:
    explicit EnemyRobotFlyingActionController(EnemyRobotFlying& character);
    void OnAnimationEvent(const AnimationPlaybackEvent& event) override;
protected:
    bool CanStartAttack(State state) const override;
    void EnterState(State state) override;
    std::optional<float> GetVerticalVelocity(float deltaTime) const override;
    bool CanFinishDamage() const override;
    float LimitMoveSpeed(float speed, const EnemyRobotActionSettings& settings) const override;
private:
    EnemyRobotFlying& m_Robot;
};
