#pragma once

#include <optional>
#include "EnemyRobotStates.h"
#include "AnimationPlaybackEvent.h"
#include <SimpleMath.h>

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

// 移動・射撃・被弾と死亡の行動状態を実行する。どの行動を選ぶかは AI 層が決める。モデルや再生時間は所有しない。
class EnemyRobotActionController final
{
public:
    using State = EnemyRobotActionState;
    // 停止距離ちょうどへ寄せた位置の浮動小数点誤差で、微小な速度の Walk が続かないようにする。
    static constexpr float kStopDistanceTolerance = 1.0e-3f;
    explicit EnemyRobotActionController(EnemyRobot& character);
    State GetState() const { return m_State; }
    // AI 層や明示要求からの開始要求。被弾・死亡は体力側の通知だけから始まる。
    bool TryStart(State state);
    // 移動系の動作が向かう位置。標的がいない場合は std::nullopt。
    void SetMoveTarget(const std::optional<DirectX::SimpleMath::Vector3>& position) { m_MoveTarget = position; }
    void Update(const StageCollisionData& collision, float deltaTime);
    // 被弾と死亡の通知。行動終了は正式なアニメーションイベントで判断する。
    void OnDamaged();
    void OnDeath();
    void OnAnimationEvent(const AnimationPlaybackEvent& event);

private:
    void ChangeState(State state);
    // 各状態の開始・毎フレーム・終了の処理。UpdateState は水平速度を返す。
    void EnterState(State state);
    DirectX::SimpleMath::Vector3 UpdateState(float deltaTime);
    void ExitState(State state);
    bool CanFinishDamage() const;
    DirectX::SimpleMath::Vector3 CalculateMoveVelocity(const EnemyRobotActionSettings& settings, float deltaTime);
    EnemyRobot& m_Character;
    std::optional<DirectX::SimpleMath::Vector3> m_MoveTarget;
    State m_State = State::Idle;
    AnimationPlaybackId m_ActionPlaybackId = 0;
    bool m_DamageAnimationFinished = false;
};