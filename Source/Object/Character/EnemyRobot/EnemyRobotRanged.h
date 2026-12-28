#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotRangedActionController.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"
#include "Object/Character/EnemyRobot/Attack/EnemyRobotShooting.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

class BulletManager;

/// 距離を保って射撃する地上の遠距離ロボット。設定ファイルは assets/settings/enemy_robot_ranged.json。
/// 一波ごとに射撃動作を一回行い、動作の "Shoot" 通知でパターンの一波を撃つ。間隔指定のパターンは通知の代わりに時間で撃つ。
/// 弾は BulletManager が所有する。
class EnemyRobotRanged final : public EnemyRobotBase
{
public:
    static constexpr EnemyRobotTraits kTraits{
        .ModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_ranged.fbx",
        .HasAlertSign = true};

    bool IsEngaging() const override { return m_AIController.IsShooting(); }
    /// bullets は同じ世界の弾。世界はこのロボットより長く生きる。
    EnemyRobotRanged(std::weak_ptr<CharacterBase> target, BulletManager& bullets);
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);

protected:
    EnemyRobotRangedActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotRangedActionController& GetActionController() const override { return m_ActionController; }
    // 個別設定とパターンを読み、弾の外見が存在することを確認する。
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnShootEvent() override;

private:
    void FireWave();
    EnemyRobotRangedActionController m_ActionController;
    EnemyRobotShooting m_Shooting;
    // m_ActionController と m_Shooting を借用するため、その後に宣言する。
    EnemyRobotRangedAIController m_AIController;
};
