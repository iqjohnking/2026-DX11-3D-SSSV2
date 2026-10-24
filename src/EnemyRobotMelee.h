#pragma once

#include "EnemyRobotBase.h"
#include "EnemyRobotMeleeAIController.h"

// 標的へ近づく近戦ロボット。資料檔は assets/settings/enemy_robot.json。
class EnemyRobotMelee final : public EnemyRobotBase
{
public:
    EnemyRobotMelee(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles);

protected:
    bool LoadCharacterData(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;

private:
    EnemyRobotMeleeAIController m_AIController;
};
