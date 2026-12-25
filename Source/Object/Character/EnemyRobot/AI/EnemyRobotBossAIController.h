#pragma once

#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyShotSequence.h"
#include "Object/Character/EnemyRobot/AI/EnemyReturnHome.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include <SimpleMath.h>

class EnemyRobotBoss;
class EnemyRobotActionControllerBase;
struct EnemyRobotShootingSettings;
struct BulletPatternSettings;

/// 王の AI。標的へ歩いて近づき、放電の距離に入れば放電し、撃てる距離で向いていれば弾のパターンを撃つ。
/// 一つの技を終えるたびに休み、その間はその場で標的を向く。見失った後は、最後に見た位置へしばらく歩き、それから元の場所へ戻る。出手の順番は待たない。
/// 更新は 感知 → 射撃中 → 帰還 → 出手 → 走位 の順。実行可否と動作の実行は行動層が判断する。
class EnemyRobotBossAIController final
{
public:
    using State = EnemyRobotActionState;
    /// memory・shooting・pattern は持ち主が保持し、この AI より長く生存する。
    EnemyRobotBossAIController(const EnemyRobotBoss& character, EnemyRobotActionControllerBase& action, EnemyTargetMemory& memory,
        const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern);

    void Update(float deltaTime);
    /// 無効になった時に、撃ちかけのパターンと休みを捨てる。
    void Reset();
    /// 一波を撃った後に呼ぶ。
    void OnWaveFired();
    /// 間隔指定のパターンで、次の波を撃つ時刻になったら一度だけ true。
    bool ConsumeTimedShot() { return m_Shots.ConsumeTimedShot(); }
    bool IsShooting() const { return m_Shots.IsShooting(); }
    bool IsDirectionLocked() const { return m_Shots.IsDirectionLocked(); }

private:
    bool TryAttack(const EnemyTargetSight& sight);
    void UpdateMovement();
    // 一つの技を終えたか中断された後の休みを始める。
    void StartRest();

    const EnemyRobotBoss& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    EnemyTargetMemory& m_Memory;
    EnemyReturnHome m_ReturnHome;
    EnemyShotSequence m_Shots;
    float m_RestRemaining = 0.0f;
    // 放電を始めてから、その行動を抜けるまで true。抜けたら休みを始める。
    bool m_IsDischarging = false;
};
