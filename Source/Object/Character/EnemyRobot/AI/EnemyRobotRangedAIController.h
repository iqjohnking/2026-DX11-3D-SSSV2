#pragma once

#include <memory>
#include <optional>
#include <random>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyShotSequence.h"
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
class EnemyRobotRangedAIController final
{
public:
    using State = EnemyRobotActionState;
    /// shooting と pattern は持ち主が保持し、この AI より長く生存する設定を借用する。
    EnemyRobotRangedAIController(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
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
    void UpdateMovement(const EnemyTargetSight& sight, float deltaTime);
    void UpdateOrbit(const EnemyTargetSight& sight);
    // この向きへ一歩進めるか。壁と、落ちる先を避ける。
    bool CanStep(const DirectX::SimpleMath::Vector3& direction) const;

    const EnemyRobotBase& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    const EnemyRobotShootingSettings& m_Shooting;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
    EnemyShotSequence m_Shots;
    // 回る向き。+1 か -1。
    float m_OrbitSign = (std::random_device{}() & 1u) ? 1.0f : -1.0f;
};
