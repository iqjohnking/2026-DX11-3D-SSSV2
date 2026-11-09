#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"

#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

// ===== 初期化 =====
EnemyRobotMelee::EnemyRobotMelee(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles)
    : EnemyRobotBase(objects, collision, std::move(particles), true), m_AIController(*this, GetActionController(), std::move(target))
{
}

bool EnemyRobotMelee::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    return EnemyRobotDataLoader::LoadCharacter(EnemyRobotDataLoader::kCharacterPath, outData, error);
}

// TODO: 近接攻撃の素材・動作が決まったら Attack 判定を接続する。現在は接近と待機だけ。
// ===== 行動の選択 =====
void EnemyRobotMelee::UpdateAI(float deltaTime)
{
    (void)deltaTime;
    m_AIController.Update();
}
