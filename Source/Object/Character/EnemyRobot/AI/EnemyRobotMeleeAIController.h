#pragma once

#include <memory>
#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include <SimpleMath.h>

struct StageCollisionData;
struct EnemyRobotMeleeAISettings;
class CharacterBase;
class CollisionSystem;
class EnemyRobotMelee;
class EnemyRobotActionControllerBase;

/// 近戦ロボットの AI。標的へ近づき、放電の開始を要求する。実行可否と動作の実行は行動層が判断する。
class EnemyRobotMeleeAIController final
{
public:
    using State = EnemyRobotActionState;
    EnemyRobotMeleeAIController(const EnemyRobotMelee& character, EnemyRobotActionControllerBase& action, std::weak_ptr<CharacterBase> target);
    /// 地形と標的から次の行動を選ぶ。移動・攻撃を実行する行動層の更新より先に呼ぶ。
    void Update(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void Reset();

private:
    bool CanMove(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings, const DirectX::SimpleMath::Vector3& direction, bool* outIsWallBlocked = nullptr) const;
    DirectX::SimpleMath::Vector3 m_ProgressPosition{};
    DirectX::SimpleMath::Vector3 m_DetourDirection{};
    float m_DetourSeconds = 0.0f;
    float m_WallApproachSeconds = 0.0f;
    float m_StuckSeconds = 0.0f;
    float m_DirectionRemaining = 0.0f;
    float m_RetryRemaining = 0.0f;
    float m_ThreatRemaining = 0.0f;
    bool m_HasProgressPosition = false;
    bool m_IsWaiting = false;
    bool UpdateWaiting(const EnemyRobotMeleeAISettings& settings, float deltaTime);
    bool UpdateWallApproach(bool isWallBlocked, const DirectX::SimpleMath::Vector3& toward,
        const EnemyRobotMeleeAISettings& settings, float deltaTime);
    bool UpdateStuck(const DirectX::SimpleMath::Vector3& position, bool canMoveDirect,
        const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void UpdateMovement(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
        const DirectX::SimpleMath::Vector3& targetPosition, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& toward, State current, bool canMoveDirect, float deltaTime);
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    bool CanApproach(const DirectX::SimpleMath::Vector3& targetPosition, State moveState) const;
    bool IsTargetInElectricRange(const DirectX::SimpleMath::Vector3& targetPosition) const;
    const EnemyRobotMelee& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
};
