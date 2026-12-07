#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
class EnemyRobotRanged;
/// 専用の攻撃処理だけを持ち、移動・被弾・死亡は共通層に任せる。
class EnemyRobotRangedActionController final : public EnemyRobotActionControllerBase
{
public:
    explicit EnemyRobotRangedActionController(EnemyRobotRanged& character);
    void OnAnimationEvent(const AnimationPlaybackEvent& event) override;
protected:
    bool CanStartAttack(State state) const override;
    void EnterState(State state) override;
    void ExitState(State state) override;
private:
    EnemyRobotRanged& m_Robot;
};
