#pragma once

#include <random>
#include <utility>
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"

class EnemyRobotBase;
class EnemyRobotActionControllerBase;
struct EnemyRobotShootingSettings;
struct BulletPatternSettings;

/// 射撃する AI が共通で使う、弾のパターンの進行。残りの波、波の間隔、向きの固定、撃ち終えた後の冷却を持つ。
/// 近すぎる距離や出手の順番のような型ごとの条件と、撃っていない間の動きは AI が決める。
class EnemyShotSequence final
{
public:
    /// 引数は全て借用する。持ち主の AI より長く生存すること。
    EnemyShotSequence(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
        const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern);

    /// 冷却が明けていて、見えている標的が射程内にいて、許容角度以内で向いているか。
    bool CanStart(const EnemyTargetSight& sight) const;
    /// 射撃の開始を行動層へ要求し、受け付けられたらパターンを始める。
    bool TryStart(const EnemyTargetSight& sight);
    /// AI の毎フレームに一度だけ呼ぶ。冷却を減らし、パターンを進める。撃っている間は true。
    /// 標的を失うか被弾・死亡で中断した場合は、パターンを閉じて false。
    bool Update(const EnemyTargetSight& sight, float deltaTime);
    /// 一波を撃った後に呼ぶ。この波でパターンを撃ち終えたら true。
    bool OnWaveFired();
    /// 撃ちかけのパターンを捨てる。冷却は始めない。
    void Reset();

    /// 間隔指定のパターンで、次の波を撃つ時刻になったら一度だけ true。
    bool ConsumeTimedShot() { return std::exchange(m_IsShotDue, false); }
    bool IsShooting() const { return m_WavesRemaining > 0; }
    bool IsDirectionLocked() const { return m_IsDirectionLocked; }
    bool IsCoolingDown() const { return m_CooldownRemaining > 0.0f; }

private:
    // 撃ち終えたか中断したパターンを閉じ、冷却を始める。
    void End();
    float PickInterval();
    // 水平の単位方向へ、許容角度以内で向いているか。
    bool IsAimed(const DirectX::SimpleMath::Vector3& direction) const;

    const EnemyRobotBase& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    const EnemyRobotShootingSettings& m_Shooting;
    const BulletPatternSettings& m_Pattern;
    float m_CooldownRemaining = 0.0f;
    // 0 ならパターンを撃っていない。
    int m_WavesRemaining = 0;
    // LockAtStart で一波目を撃った後は、向きを変えない。
    bool m_IsDirectionLocked = false;
    // 間隔指定のパターンだけが使う。
    float m_SecondsUntilNextShot = 0.0f;
    bool m_IsShotDue = false;
    std::mt19937 m_Random{std::random_device{}()};
};
