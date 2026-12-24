#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotFlyingActionController.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotFlyingAIController.h"
#include "Object/Character/EnemyRobot/Attack/EnemyRobotShooting.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

class BulletManager;

/// 地形から一定の高さに浮いて射撃するロボット。設定ファイルは assets/settings/enemy_robot_flying.json。
/// 目的地へ飛び切ってから撃ち、一波ごとに左右の腕を交互に使い、機首を標的の高さへ向ける。弾は BulletManager が所有する。
class EnemyRobotFlying final : public EnemyRobotBase
{
public:
    bool IsEngaging() const override { return m_AIController.IsShooting(); }
    bool IsAwareOfTarget() const override { return m_AIController.IsAwareOfTarget(); }
    /// bullets は同じ世界の弾。世界はこのロボットより長く生きる。
    EnemyRobotFlying(std::weak_ptr<CharacterBase> target, BulletManager& bullets);

protected:
    EnemyRobotFlyingActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotFlyingActionController& GetActionController() const override { return m_ActionController; }
    // 個別設定とパターンを読み、弾の外見が存在することを確認する。
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnShootEvent() override;
    std::optional<float> GetAimPitch() const override;

private:
    friend class EnemyRobotFlyingActionController;
    void FireWave();
    EnemyRobotFlyingActionController m_ActionController;
    EnemyRobotShooting m_Shooting;
    float m_HoverReturnSpeed = 0.0f;
    // 目的地の手前で、速度を残りの距離×この値まで落とす。
    float m_FlightEaseRate = 0.0f;
    bool m_IsOtherArm = false;
    // m_ActionController と m_Shooting を借用するため、その後に宣言する。
    EnemyRobotFlyingAIController m_AIController;
};
