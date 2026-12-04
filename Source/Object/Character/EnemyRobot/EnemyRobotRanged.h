#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotRangedActionController.h"
#include <cstdint>
#include "Object/Projectile/Definition/BulletPatternSettings.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"

class BulletManager;

// 距離を保って射撃する遠距離ロボット。設定ファイルは assets/settings/enemy_robot_ranged.json。
// 一波ごとに射撃動作を一回行い、動作の "Shoot" 通知でパターンの一波を撃つ。弾は BulletManager が所有する。
class EnemyRobotRanged final : public EnemyRobotBase
{
public:
    EnemyRobotRanged(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles, BulletManager& bullets);

protected:
    EnemyRobotRangedActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotRangedActionController& GetActionController() const override { return m_ActionController; }
    // 個別設定とパターンを読み、弾の外見が存在することを確認する。
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnShootEvent();

private:
    friend class EnemyRobotRangedActionController;
    EnemyRobotRangedActionController m_ActionController;
    BulletManager& m_Bullets;
    EnemyRobotShootingSettings m_Shooting;
    BulletPatternSettings m_Pattern;
    std::uint32_t m_ProjectileStyleIndex = 0;
    // m_ActionController・m_Shooting・m_Pattern を借用するため、その後に宣言する。
    EnemyRobotRangedAIController m_AIController;
};
