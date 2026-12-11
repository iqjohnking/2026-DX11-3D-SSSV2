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

/// 地上の遠距離ロボットの AI。射程まで近づき、近すぎれば後退し、標的へ向いたらパターンを撃つ。
/// 撃てる距離で順番や冷却を待つ間は、標的の周りを回る。見失った後は、最後に見た位置へしばらく歩く。
/// 更新は 感知 → 出手中 → 出手 → 走位 の順。実行可否と動作の実行は行動層が判断する。
class EnemyRobotRangedAIController final : public EnemyRobotShooterAI
{
public:
    using State = EnemyRobotActionState;
    /// shooting と pattern は持ち主が保持し、この AI より長く生存する設定を借用する。
    EnemyRobotRangedAIController(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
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
    void UpdateMovement(const EnemyTargetSight& sight, float deltaTime);
    void UpdateOrbit(const EnemyTargetSight& sight);
    // この向きへ一歩進めるか。壁と、落ちる先を避ける。
    bool CanStep(const DirectX::SimpleMath::Vector3& direction) const;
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
    // 回る向き。+1 か -1。
    float m_OrbitSign = (std::random_device{}() & 1u) ? 1.0f : -1.0f;
    // 0 ならパターンを撃っていない。
    int m_WavesRemaining = 0;
    // LockAtStart で一波目を撃った後は、向きを変えない。
    bool m_IsDirectionLocked = false;
    // 間隔指定のパターンだけが使う。
    float m_SecondsUntilNextShot = 0.0f;
    bool m_IsShotDue = false;
    std::mt19937 m_Random{std::random_device{}()};
};
