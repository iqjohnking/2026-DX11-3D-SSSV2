#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotRangedActionController.h"
#include "Object/Bullet/Definition/BulletPatternSettings.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotShooterAI.h"


/// 距離を保って射撃する遠距離ロボット。設定ファイルは assets/settings/enemy_robot_ranged.json。
/// 一波ごとに射撃動作を一回行い、動作の "Shoot" 通知でパターンの一波を撃つ。間隔指定のパターンは通知の代わりに時間で撃つ。
/// 弾は BulletManager が所有する。
class BulletManager;

class EnemyRobotRanged final : public EnemyRobotBase
{
public:
    bool IsEngaging() const override { return m_AIController->IsShooting(); }
    /// bullets は同じ世界の弾。世界はこのロボットより長く生きる。
    EnemyRobotRanged(std::weak_ptr<CharacterBase> target, BulletManager& bullets, bool isFlying = false);

protected:
    EnemyRobotRangedActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotRangedActionController& GetActionController() const override { return m_ActionController; }
    // 個別設定とパターンを読み、弾の外見が存在することを確認する。
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnShootEvent();
    std::optional<float> GetAimPitch() const override;

private:
    friend class EnemyRobotRangedActionController;
    void FireWave();
    BulletManager& m_Bullets;
    EnemyRobotRangedActionController m_ActionController;
    EnemyRobotShootingSettings m_Shooting;
    BulletPatternSettings m_Pattern;
    float m_ShotPitch = 0.0f;
    // 浮遊型は一波ごとに左右の腕を交互に使う。
    bool m_IsOtherArm = false;
    // m_ActionController・m_Shooting・m_Pattern を借用するため、その後に宣言する。
    std::unique_ptr<EnemyRobotShooterAI> m_AIController;
};
