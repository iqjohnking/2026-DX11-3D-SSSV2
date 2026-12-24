#pragma once

#include <memory>
#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyShotSequence.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobotBase;
class EnemyRobotActionControllerBase;
struct EnemyRobotShootingSettings;
struct BulletPatternSettings;

/// 浮遊する遠距離ロボットの AI。射程の外か近すぎる時は目的地を一度だけ決め、飛び切ってから撃つ。
/// 撃ち終えた後はその場で休む。見失った後は、最後に見た位置へしばらく飛ぶ。
/// 更新は 感知 → 出手中 → 出手 → 休息 → 走位 の順。実行可否と動作の実行は行動層が判断する。
class EnemyRobotFlyingAIController final
{
public:
    using State = EnemyRobotActionState;
    /// shooting と pattern は持ち主が保持し、この AI より長く生存する設定を借用する。
    EnemyRobotFlyingAIController(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
        const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
        std::weak_ptr<CharacterBase> target);

    void Update(float deltaTime);
    void OnWaveFired() { m_Shots.OnWaveFired(); }
    bool ConsumeTimedShot() { return m_Shots.ConsumeTimedShot(); }
    bool IsShooting() const { return m_Shots.IsShooting(); }
    /// 標的を見ているか、見失った後もまだ追っている。
    bool IsAwareOfTarget() const { return m_Memory.HasTarget(); }
    bool IsDirectionLocked() const { return m_Shots.IsDirectionLocked(); }
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    std::shared_ptr<CharacterBase> GetTarget() const { return m_Target.lock(); }

private:
    bool TryAttack(const EnemyTargetSight& sight);
    bool UpdateRest();
    // 目的地への移動。移動している間は true。
    bool UpdateFlight(const EnemyTargetSight& sight, float deltaTime);
    void UpdateMovement(const EnemyTargetSight& sight, float deltaTime);

    const EnemyRobotBase& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    const EnemyRobotShootingSettings& m_Shooting;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
    EnemyShotSequence m_Shots;
    // 向かっている目的地。壁などで着けない場合は残り時間で打ち切る。
    std::optional<DirectX::SimpleMath::Vector3> m_Destination;
    float m_FlightRemaining = 0.0f;
    bool m_IsRetreating = false;
};
