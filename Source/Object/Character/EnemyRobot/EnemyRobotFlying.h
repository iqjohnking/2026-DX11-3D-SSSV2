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
    static constexpr EnemyRobotTraits kTraits{
        .ModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_flying.fbx",
        .IsFlying = true,
        .HasAlertSign = true};

    bool IsEngaging() const override { return m_AIController.IsShooting(); }
    /// bullets は同じ世界の弾。世界はこのロボットより長く生きる。
    EnemyRobotFlying(std::weak_ptr<CharacterBase> target, BulletManager& bullets);
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    void AssignArea(const AreaMovementSettings& settings, std::vector<BoundingBoxAABB> areaBounds, std::optional<float> flyingHeight) override;

protected:
    EnemyRobotFlyingActionController& GetActionController() override { return m_ActionController; }
    const EnemyRobotFlyingActionController& GetActionController() const override { return m_ActionController; }
    // 個別設定とパターンを読み、弾の外見が存在することを確認する。
    bool InitializeVariant(EnemyRobotData& outData, std::string& error) override;
    void UpdateAI(float deltaTime) override;
    void OnShootEvent() override;
    // 移動中は進む側へ、狙っている間は標的の高さへ機首を傾ける。被弾・死亡中は水平へ戻す。
    void UpdateTilt(float deltaTime) override;
    DirectX::SimpleMath::Matrix GetTiltLocal() const override;
    void TiltHurtCapsule(BoundingCapsule& capsule) const override;

private:
    friend class EnemyRobotFlyingActionController;
    void FireWave();
    // 機首で狙う仰角。狙っていなければ空。
    std::optional<float> GetAimPitch() const;
    EnemyRobotFlyingActionController m_ActionController;
    EnemyRobotShooting m_Shooting;
    // 保つ、真下の地形からの高さ。設定ファイルの値を区域が上書きする。
    float m_DefaultHoverHeight = 0.0f;
    float m_HoverHeight = 0.0f;
    float m_HoverReturnSpeed = 0.0f;
    EnemyRobotTiltSettings m_Tilt{};
    float m_TiltAngle = 0.0f;
    // 目的地の手前で、速度を残りの距離×この値まで落とす。
    float m_FlightEaseRate = 0.0f;
    bool m_IsOtherArm = false;
    // m_ActionController と m_Shooting を借用するため、その後に宣言する。
    EnemyRobotFlyingAIController m_AIController;
};
