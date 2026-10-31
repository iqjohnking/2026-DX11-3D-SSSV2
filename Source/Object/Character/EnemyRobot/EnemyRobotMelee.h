#pragma once

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.h"

// 標的へ近づく近戦ロボット。設定ファイルは assets/settings/enemy_robot.json。
class EnemyRobotMelee final : public EnemyRobotBase
{
public:
    EnemyRobotMelee(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles);

protected:
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;

private:
    EnemyRobotMeleeAIController m_AIController;
};
