#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
class EnemyRobotBoss;
/// 王の行動。射撃と放電の両方を受け付け、移動・被弾・死亡は共通層に任せる。
class EnemyRobotBossActionController final : public EnemyRobotActionControllerBase
{
public:
    explicit EnemyRobotBossActionController(EnemyRobotBoss& character);
    void Update(const StageCollisionData& collision, float deltaTime) override;
    void OnAnimationEvent(const AnimationPlaybackEvent& event) override;
protected:
    bool CanStartAttack(State state) const override;
    void EnterState(State state) override;
    void ExitState(State state) override;
private:
    void UpdateElectricAttack(float deltaTime);
    EnemyRobotBoss& m_Robot;
};
