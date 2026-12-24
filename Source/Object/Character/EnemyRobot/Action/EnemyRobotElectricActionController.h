#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
class EnemyRobotElectricAttack;
/// 体の周りへ放電する型の共通の行動。放電の時間と判定は EnemyRobotElectricAttack に任せ、状態と放電動作を合わせて進める。
class EnemyRobotElectricActionController : public EnemyRobotActionControllerBase
{
public:
    /// electricAttack は持ち主の部品を借用する。この行動より長く生存すること。
    EnemyRobotElectricActionController(EnemyRobotBase& character, EnemyRobotElectricAttack& electricAttack);
    void Update(const StageCollisionData& collision, float deltaTime) override;
    void OnAnimationEvent(const AnimationPlaybackEvent& event) override;
    /// 放電の行動中なら待機へ戻す。
    void CancelElectricAttack();
protected:
    bool CanStartAttack(State state) const override;
    void EnterState(State state) override;
    void ExitState(State state) override;
    /// 蓄電を始めた時に true、放電したか行動を抜けた時に false で呼ぶ。機体ごとの蓄電の見た目を切り替える。
    virtual void OnChargingChanged(bool isCharging) { (void)isCharging; }
private:
    void UpdateElectricAttack(float deltaTime);
    EnemyRobotElectricAttack& m_ElectricAttack;
};
