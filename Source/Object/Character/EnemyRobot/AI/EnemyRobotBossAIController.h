#pragma once

#include <memory>
#include <optional>
#include <random>
#include <utility>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobotBoss;
class EnemyRobotActionControllerBase;
struct EnemyRobotShootingSettings;
struct BulletPatternSettings;

/// 王の AI。標的へ歩いて近づき、放電の距離に入れば放電し、撃てる距離で向いていれば弾のパターンを撃つ。
/// 一つの技を終えるたびに休み、その間はその場で標的を向く。見失った後は、最後に見た位置へしばらく歩く。出手の順番は待たない。
/// 更新は 感知 → 射撃中 → 出手 → 走位 の順。実行可否と動作の実行は行動層が判断する。
class EnemyRobotBossAIController final
{
public:
    using State = EnemyRobotActionState;
    /// shooting と pattern は持ち主が保持し、この AI より長く生存する設定を借用する。
    EnemyRobotBossAIController(const EnemyRobotBoss& character, EnemyRobotActionControllerBase& action,
        const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern, std::weak_ptr<CharacterBase> target);

    void Update(float deltaTime);
    /// 無効になった時に、撃ちかけのパターンと休みを捨てる。
    void Reset();
    /// 一波を撃った後に呼ぶ。
    void OnWaveFired();
    /// 間隔指定のパターンで、次の波を撃つ時刻になったら一度だけ true。
    bool ConsumeTimedShot() { return std::exchange(m_IsShotDue, false); }
    bool IsShooting() const { return m_WavesRemaining > 0; }
    /// 標的を見ているか、見失った後もまだ追っている。
    bool IsAwareOfTarget() const { return m_Memory.HasTarget(); }
    bool IsDirectionLocked() const { return m_IsDirectionLocked; }
    /// 狙う位置。生きている敵対の標的がいなければ空。
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    std::shared_ptr<CharacterBase> GetTarget() const { return m_Target.lock(); }

private:
    EnemyTargetSight UpdatePerception();
    // 撃っている間は true。中断した場合は後の手順へ進む。
    bool UpdateOngoingShot(const EnemyTargetSight& sight, float deltaTime);
    bool TryAttack(const EnemyTargetSight& sight);
    void UpdateMovement(const EnemyTargetSight& sight, float deltaTime);
    // 撃ち終えたか中断したパターンを閉じ、冷却と休みを始める。
    void EndPattern();
    float PickInterval();
    // 水平の単位方向へ、許容角度以内で向いているか。
    bool IsAimed(const DirectX::SimpleMath::Vector3& direction) const;

    const EnemyRobotBoss& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    const EnemyRobotShootingSettings& m_Shooting;
    const BulletPatternSettings& m_Pattern;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
    float m_CooldownRemaining = 0.0f;
    float m_RestRemaining = 0.0f;
    // 放電を始めてから、その行動を抜けるまで true。抜けたら休みを始める。
    bool m_IsDischarging = false;
    // 0 ならパターンを撃っていない。
    int m_WavesRemaining = 0;
    // LockAtStart で一波目を撃った後は、向きを変えない。
    bool m_IsDirectionLocked = false;
    // 間隔指定のパターンだけが使う。
    float m_SecondsUntilNextShot = 0.0f;
    bool m_IsShotDue = false;
    std::mt19937 m_Random{std::random_device{}()};
};
