#pragma once

#include <memory>
#include <optional>
#include <SimpleMath.h>

class CharacterBase;

/// 射撃ロボットが AI に求める操作。地上型と浮遊型の AI がそれぞれ実装する。
class EnemyRobotShooterAI
{
public:
    virtual ~EnemyRobotShooterAI() = default;
    /// 次の行動を選ぶ。行動層の更新より先に呼ぶ。
    virtual void Update(float deltaTime) = 0;
    /// 一波を撃った後に呼ぶ。
    virtual void OnWaveFired() = 0;
    /// 間隔指定のパターンで、次の波を撃つ時刻になったら一度だけ true。
    virtual bool ConsumeTimedShot() = 0;
    virtual bool IsShooting() const = 0;
    virtual bool IsDirectionLocked() const = 0;
    /// 狙う位置。生きている敵対の標的がいなければ空。
    virtual std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const = 0;
    virtual std::shared_ptr<CharacterBase> GetTarget() const = 0;
};
