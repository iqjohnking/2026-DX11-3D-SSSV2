#pragma once

#include <memory>
#include <optional>
#include <random>
#include <utility>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotShooterAI.h"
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
class EnemyRobotFlyingAIController final : public EnemyRobotShooterAI
{
public:
    using State = EnemyRobotActionState;
    /// shooting と pattern は持ち主が保持し、この AI より長く生存する設定を借用する。
    EnemyRobotFlyingAIController(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
        const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
        std::weak_ptr<CharacterBase> target);

    void Update(float deltaTime) override;
    void OnWaveFired() override;
    bool ConsumeTimedShot() override { return std::exchange(m_IsShotDue, false); }
    bool IsShooting() const override { return m_WavesRemaining > 0; }
    bool IsDirectionLocked() const override { return m_IsDirectionLocked; }
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const override;
    std::shared_ptr<CharacterBase> GetTarget() const override { return m_Target.lock(); }

private:
    EnemyTargetSight UpdatePerception();
    // 撃っている間は true。中断した場合は後の手順へ進む。
    bool UpdateOngoingAttack(const EnemyTargetSight& sight, float deltaTime);
    bool TryAttack(const EnemyTargetSight& sight);
    bool UpdateRest();
    // 目的地への移動。移動している間は true。
    bool UpdateFlight(const EnemyTargetSight& sight, float deltaTime);
    void UpdateMovement(const EnemyTargetSight& sight, float deltaTime);
    // 撃ち終えたか中断したパターンを閉じ、冷却を始める。
    void EndPattern();
    float PickInterval();
    // 水平の単位方向へ、許容角度以内で向いているか。
    bool IsAimed(const DirectX::SimpleMath::Vector3& direction) const;

    const EnemyRobotBase& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    const EnemyRobotShootingSettings& m_Shooting;
    const BulletPatternSettings& m_Pattern;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
    float m_CooldownRemaining = 0.0f;
    // 向かっている目的地。壁などで着けない場合は残り時間で打ち切る。
    std::optional<DirectX::SimpleMath::Vector3> m_Destination;
    float m_FlightRemaining = 0.0f;
    bool m_IsRetreating = false;
    // 0 ならパターンを撃っていない。
    int m_WavesRemaining = 0;
    // LockAtStart で一波目を撃った後は、向きを変えない。
    bool m_IsDirectionLocked = false;
    // 間隔指定のパターンだけが使う。
    float m_SecondsUntilNextShot = 0.0f;
    bool m_IsShotDue = false;
    std::mt19937 m_Random{std::random_device{}()};
};
