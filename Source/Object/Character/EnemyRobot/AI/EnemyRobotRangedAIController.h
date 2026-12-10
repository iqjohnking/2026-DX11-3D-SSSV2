#pragma once

#include <memory>
#include <optional>
#include <random>
#include <utility>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobotBase;
class EnemyRobotActionControllerBase;
struct EnemyRobotShootingSettings;
struct BulletPatternSettings;

/// 遠距離ロボットの AI。射程まで近づき、近すぎれば後退し、標的へ向いたらパターンを撃つ。
/// パターンは一波ごとに射撃動作を一回要求し、被弾・死亡・標的の喪失で残りの波を取り消す。
/// 浮遊型は射程の外か近すぎる時に目的地を一度だけ決め、そこへ飛び切ってから撃つ。
/// 見失った後は、最後に見た位置へしばらく歩く。
/// 実行可否と動作の実行は行動層が判断する。
class EnemyRobotRangedAIController final
{
public:
    using State = EnemyRobotActionState;
    /// shooting と pattern は持ち主が保持し、この AI より長く生存する設定を借用する。
    EnemyRobotRangedAIController(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
        const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
        std::weak_ptr<CharacterBase> target);
    /// 射程や残りの波を確認して次の行動を選ぶ。行動層の更新より先に呼ぶ。
    void Update(float deltaTime);
    /// 間隔指定のパターンで、次の波を撃つ時刻になったら一度だけ true。
    bool ConsumeTimedShot() { return std::exchange(m_IsShotDue, false); }
    bool IsShooting() const { return m_WavesRemaining > 0; }
    /// 射撃動作の "Shoot" 通知で一波を撃った後に呼ぶ。
    void OnWaveFired();

    bool IsDirectionLocked() const { return m_IsDirectionLocked; }
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    std::shared_ptr<CharacterBase> GetTarget() const { return m_Target.lock(); }

private:
    State SelectAction(const DirectX::SimpleMath::Vector3& toward, float distance) const;
    // 水平の単位方向へ、許容角度以内で向いているか。
    bool IsAimed(const DirectX::SimpleMath::Vector3& direction) const;
    // 撃ち終えたか中断したパターンを閉じ、冷却を始める。
    void EndPattern();
    float PickInterval();
    // 浮遊型の目的地への移動。移動している間は true。
    bool UpdateFlight(const DirectX::SimpleMath::Vector3& target, const DirectX::SimpleMath::Vector3& toward,
        float distance, float deltaTime);
    const EnemyRobotBase& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    const EnemyRobotShootingSettings& m_Shooting;
    const BulletPatternSettings& m_Pattern;
    std::weak_ptr<CharacterBase> m_Target;
    EnemyTargetMemory m_Memory;
    float m_CooldownRemaining = 0.0f;
    // 浮遊型が向かっている目的地。壁などで着けない場合は残り時間で打ち切る。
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
