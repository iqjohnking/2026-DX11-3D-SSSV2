#pragma once

#include <memory>
#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyShotSequence.h"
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
    bool ConsumeTimedShot() { return m_Shots.ConsumeTimedShot(); }
    bool IsShooting() const { return m_Shots.IsShooting(); }
    /// 標的を見ているか、見失った後もまだ追っている。
    bool IsAwareOfTarget() const { return m_Memory.HasTarget(); }
    bool IsDirectionLocked() const { return m_Shots.IsDirectionLocked(); }
    /// 狙う位置。生きている敵対の標的がいなければ空。
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    std::shared_ptr<CharacterBase> GetTarget() const { return m_Target.lock(); }

private:
    bool TryAttack(const EnemyTargetSight& sight);
    void UpdateMovement(const EnemyTargetSight& sight, float deltaTime);
    // 一つの技を終えたか中断された後の休みを始める。
    void StartRest();

    const EnemyRobotBoss& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
    EnemyShotSequence m_Shots;
    float m_RestRemaining = 0.0f;
    // 放電を始めてから、その行動を抜けるまで true。抜けたら休みを始める。
    bool m_IsDischarging = false;
};
