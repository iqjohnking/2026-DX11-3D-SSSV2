#pragma once

#include <memory>
#include "EnemyRobotStates.h"
#include "AnimationPlaybackEvent.h"
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobot;
struct StageCollisionData;

// 一動作の完全な設定。調整値は assets/settings/enemy_robot.json の actionDefaults と各動作の差分に置く。
struct EnemyRobotActionSettings
{
    float DetectionRange = 0.0f;
    float StopDistance = 0.0f;
    float MaxSpeed = 0.0f;
    float TurnSpeed = 0.0f; // ラジアン/秒。
};

// 各動作の設定を値で保持する。値は EnemyRobotDataLoader が資料檔から作る。
struct EnemyRobotActionSettingsSet
{
    EnemyRobotActionSettings Idle;
    EnemyRobotActionSettings Walk;
    EnemyRobotActionSettings WalkBack;
    EnemyRobotActionSettings Run;
    EnemyRobotActionSettings Shoot;
    EnemyRobotActionSettings Damaged;
    EnemyRobotActionSettings Dead;

    const EnemyRobotActionSettings* Find(EnemyRobotActionState state) const
    {
        switch (state)
        {
        case EnemyRobotActionState::Idle: return &Idle;
        case EnemyRobotActionState::Walk: return &Walk;
        case EnemyRobotActionState::WalkBack: return &WalkBack;
        case EnemyRobotActionState::Run: return &Run;
        case EnemyRobotActionState::Shoot: return &Shoot;
        case EnemyRobotActionState::Damaged: return &Damaged;
        case EnemyRobotActionState::Dead: return &Dead;
        default: return nullptr;
        }
    }
};

// 追跡・移動・被弾と死亡の行動状態を管理する。モデルや再生時間は所有しない。
class EnemyRobotActionController final
{
public:
    using State = EnemyRobotActionState;
    EnemyRobotActionController(EnemyRobot& character, std::weak_ptr<CharacterBase> target);
    State GetState() const { return m_State; }
    // 明示要求専用。新しい三動作は自動選択や入力に接続しない。
    bool TryStart(State state);
    void Update(const StageCollisionData& collision, float deltaTime);
    // 被弾と死亡の通知。行動終了は正式なアニメーションイベントで判断する。
    void OnDamaged();
    void OnDeath();
    void OnAnimationEvent(const AnimationPlaybackEvent& event);

private:
    void ChangeState(State state);
    DirectX::SimpleMath::Vector3 CalculateApproachVelocity(float deltaTime);
    EnemyRobot& m_Character;
    std::weak_ptr<CharacterBase> m_Target;
    State m_State = State::Idle;
    AnimationPlaybackId m_ActionPlaybackId = 0;
    bool m_DamageAnimationFinished = false;
};