#pragma once

#include <memory>
#include <optional>
#include <random>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include <SimpleMath.h>

struct StageCollisionData;
struct EnemyRobotMeleeAISettings;
class CharacterBase;
class CollisionSystem;
class EnemyRobotMelee;
class EnemyRobotActionControllerBase;

/// 近戦ロボットの AI。標的へ近づき、放電の開始を要求する。見失った後は、最後に見た位置へしばらく歩く。
/// 順番が来るまでは標的の周りを回り、反撃の距離に入られたら順番を待たずに詰める。
/// 更新は 出手中 → 感知 → 出手 → 休息 → 走位 の順。出手中は感知もしない。実行可否と動作の実行は行動層が判断する。
class EnemyRobotMeleeAIController final
{
public:
    using State = EnemyRobotActionState;
    EnemyRobotMeleeAIController(const EnemyRobotMelee& character, EnemyRobotActionControllerBase& action, std::weak_ptr<CharacterBase> target);
    /// 地形と標的から次の行動を選ぶ。移動・攻撃を実行する行動層の更新より先に呼ぶ。
    void Update(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void Reset();
    /// 出手のために詰めている。
    bool IsEngaging() const { return m_IsEngaging; }
    /// 標的を見ているか、見失った後もまだ追っている。
    bool IsAwareOfTarget() const { return m_Memory.HasTarget(); }

private:
    void UpdateTurn(const EnemyTargetSight& sight, float deltaTime);
    // 順番待ちの周回。扱った場合は true。遠い間は false で、通常の接近に任せる。
    bool UpdateOrbit(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings, const EnemyTargetSight& sight);
    bool m_IsEngaging = false;
    bool m_HasTurn = false;
    float m_TurnRemaining = 0.0f;
    float m_TurnSeconds = 0.0f;
    // 回る向き。+1 か -1。
    float m_OrbitSign = (std::random_device{}() & 1u) ? 1.0f : -1.0f;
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
    // 攻撃・被弾・死亡・落下の間は true。
    bool UpdateOngoingAttack(State current);
    EnemyTargetSight UpdatePerception();
    bool TryAttack(const EnemyTargetSight& sight);
    // 進めなくなった後の休み。
    bool UpdateRest(const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void UpdateMovement(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
        const EnemyTargetSight& sight, const DirectX::SimpleMath::Vector3& goal, State current, float deltaTime);
    bool UpdateWallApproach(bool isWallBlocked, const DirectX::SimpleMath::Vector3& toward,
        const EnemyRobotMeleeAISettings& settings, float deltaTime);
    bool UpdateStuck(const DirectX::SimpleMath::Vector3& position, bool canMoveDirect,
        const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void UpdateWalk(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
        const DirectX::SimpleMath::Vector3& goal, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& toward, State current, bool canMoveDirect, float deltaTime);
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    bool CanApproach(const DirectX::SimpleMath::Vector3& targetPosition, State moveState) const;
    bool IsTargetInElectricRange(const DirectX::SimpleMath::Vector3& targetPosition) const;
    const EnemyRobotMelee& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
};
