#pragma once

#include <cstdint>
#include "EnemyRobotBase.h"
#include "EnemyRobotRangedAIController.h"

// 距離を保って射撃する遠距離ロボット。資料檔は assets/settings/enemy_robot_ranged.json。
// 弾は BulletManager が所有する。現在は外見と地形との命中だけで、ダメージは持たない。
class EnemyRobotRanged final : public EnemyRobotBase
{
public:
    EnemyRobotRanged(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles);

protected:
    bool LoadCharacterData(EnemyRobotData& outData, std::string& error) override;
    // 資料檔の弾の外見名を BulletManager の番号へ変換する。見つからなければ作成しない。
    bool InitializeVariant(std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnShootEvent() override;

private:
    EnemyRobotShootingSettings m_Shooting;
    std::uint32_t m_ProjectileStyleIndex = 0;
    // m_Shooting を借用するため、その後に宣言する。
    EnemyRobotRangedAIController m_AIController;
};
