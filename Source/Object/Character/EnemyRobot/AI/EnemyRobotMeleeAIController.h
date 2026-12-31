#pragma once

#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyReturnHome.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include "Object/Character/EnemyRobot/AI/EnemyWalkAroundTarget.h"
#include <SimpleMath.h>

struct StageCollisionData;
struct EnemyRobotMeleeAISettings;
class CollisionSystem;
class EnemyRobotMelee;
class EnemyRobotActionControllerBase;

/// 近戦ロボットの AI。標的へ近づき、離れていれば跳び蹴り、近ければ放電の開始を要求する。見失った後は、最後に見た位置へしばらく歩き、それから元の場所へ戻る。
/// 順番が来るまでは標的の周りを回り、反撃の距離に入られたら順番を待たずに詰める。
/// 更新は 出手中 → 感知 → 感嘆符の待ち → 帰還 → 出手 → 休息 → 走位 の順。出手中は感知もしない。実行可否と動作の実行は行動層が判断する。
class EnemyRobotMeleeAIController final
{
public:
    using State = EnemyRobotActionState;
    /// memory は持ち主が保持し、この AI より長く生存する。
    EnemyRobotMeleeAIController(const EnemyRobotMelee& character, EnemyRobotActionControllerBase& action,
        EnemyTargetMemory& memory);
    /// 地形と標的から次の行動を選ぶ。移動・攻撃を実行する行動層の更新より先に呼ぶ。
    void Update(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void Reset();
    /// 出手のために詰めている。
    bool IsEngaging() const { return m_IsEngaging; }

private:
    void UpdateTurn(const EnemyTargetSight& sight, float deltaTime);
    // 順番待ちの周回。扱った場合は true。遠い間は false で、通常の接近に任せる。
    bool UpdateWalkAroundTarget(const StageCollisionData& collision, const EnemyTargetSight& sight);
    bool m_IsEngaging = false;
    bool m_HasTurn = false;
    float m_TurnRemaining = 0.0f;
    float m_TurnSeconds = 0.0f;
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
    // 歩いている途中の記録と、進めなくなった後の休みを捨てる。
    void ResetMovement();
    // 進み具合の記録だけを捨てる。自分の意思で進まない間に、移動の失敗を数えないため。
    void ResetProgress();
    // 近ければ放電、順番か反撃で詰めている間に届く距離なら跳び蹴り。
    bool TryAttack(const StageCollisionData& collision, const EnemyTargetSight& sight);
    // 進めなくなった後の休み。
    bool UpdateRest(const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void UpdateMovement(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
        const EnemyTargetSight& sight, const DirectX::SimpleMath::Vector3& goal, State current, float deltaTime);
    // 標的が区域の外にいて、これ以上近づけない間は、その場で標的を向いて待つ。待っている間は true。
    bool WaitAtAreaEdge(const DirectX::SimpleMath::Vector3& goal, const DirectX::SimpleMath::Vector3& destination, float distance);
    bool UpdateWallApproach(bool isWallBlocked, const DirectX::SimpleMath::Vector3& toward,
        const EnemyRobotMeleeAISettings& settings, float deltaTime);
    bool UpdateStuck(const DirectX::SimpleMath::Vector3& position, bool canMoveDirect,
        const EnemyRobotMeleeAISettings& settings, float deltaTime);
    void UpdateWalk(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
        const DirectX::SimpleMath::Vector3& goal, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& toward, State current, bool canMoveDirect, float deltaTime);
    bool CanApproach(const DirectX::SimpleMath::Vector3& targetPosition, State moveState) const;
    bool IsTargetInElectricRange(const DirectX::SimpleMath::Vector3& targetPosition) const;
    const EnemyRobotMelee& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    EnemyTargetMemory& m_Memory;
    EnemyReturnHome m_ReturnHome;
    EnemyWalkAroundTarget m_WalkAroundTarget;
};
