#pragma once

#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionSettings.h"
#include "Graphics/Animation/AnimationPlaybackEvent.h"
#include <SimpleMath.h>

class EnemyRobotBase;
struct StageCollisionData;

// 移動・攻撃・被弾と死亡の行動状態を実行する。どの行動を選ぶかは AI 層が決める。
class EnemyRobotActionController final
{
public:
    using State = EnemyRobotActionState;
    // 停止距離ちょうどへ寄せた位置の浮動小数点誤差で、微小な速度の Walk が続かないようにする。
    static constexpr float kStopDistanceTolerance = 1.0e-3f;
    explicit EnemyRobotActionController(EnemyRobotBase& character);
    State GetState() const { return m_State; }
    // AI 層や明示要求からの開始要求。被弾・死亡は体力側の通知だけから始まる。
    bool TryStart(State state);
    // 充電中だけ 0～1 の進捗を返す。
    std::optional<float> GetElectricChargeProgress() const;
    void CancelElectricAttack();
    // 移動系の動作が向かう位置。待機・射撃中は向きだけを合わせる。標的がいない場合は std::nullopt。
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
    void UpdateElectricAttack(float deltaTime);
    bool CanFinishDamage() const;
    DirectX::SimpleMath::Vector3 CalculateMoveVelocity(const EnemyRobotActionSettings& settings, float deltaTime);
    void FaceMoveTarget(float maxAngle);
    // 水平方向へ、指定された角度の上限内で向きを近づける。
    void RotateToward(const DirectX::SimpleMath::Vector3& direction, float maxAngle);
    EnemyRobotBase& m_Character;
    std::optional<DirectX::SimpleMath::Vector3> m_MoveTarget;
    State m_State = State::Idle;
    AnimationPlaybackId m_ActionPlaybackId = 0;
    bool m_IsDamageAnimationFinished = false;
    float m_ElectricChargeRemainingSeconds = 0.0f;
    float m_ElectricRecoveryRemainingSeconds = 0.0f;
    bool m_HasDischarged = false;
};
