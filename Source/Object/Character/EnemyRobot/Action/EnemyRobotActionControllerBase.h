#pragma once

#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionSettings.h"
#include "Graphics/Animation/AnimationPlaybackEvent.h"
#include <SimpleMath.h>

class EnemyRobotBase;
struct StageCollisionData;

/// 移動・攻撃・被弾と死亡の行動状態を実行する。どの行動を選ぶかは AI 層が決める。
class EnemyRobotActionControllerBase
{
public:
    using State = EnemyRobotActionState;
    // 停止距離ちょうどへ寄せた位置の浮動小数点誤差で、微小な速度の Walk が続かないようにする。
    static constexpr float kStopDistanceTolerance = 1.0e-3f;
    virtual ~EnemyRobotActionControllerBase() = default;
    explicit EnemyRobotActionControllerBase(EnemyRobotBase& character);
    State GetState() const { return m_State; }
    /// AI などから通常行動の開始を要求する。被弾と死亡への遷移は OnDamaged と OnDeath で受け付ける。
    bool TryStart(State state);
    /// 移動時に優先するワールド方向。std::nullopt なら、目標位置がある場合だけそちらに向かう。
    void SetMoveDirection(const std::optional<DirectX::SimpleMath::Vector3>& direction) { m_MoveDirection = direction; }
    /// 移動先のワールド座標。待機・射撃中はこの位置に向くだけ。目標がなければ std::nullopt。
    /// stopDistance は移動先の手前で止まる距離。空なら動作の設定を使う。
    void SetMoveTarget(const std::optional<DirectX::SimpleMath::Vector3>& position, const std::optional<float>& stopDistance = std::nullopt)
    {
        m_MoveTarget = position;
        m_StopDistance = stopDistance;
    }
    /// 指定すると、移動先を向いたまま移動方向へこの速さで進む（横歩き）。待機中は移動先を向く。
    void SetStrafeSpeed(const std::optional<float>& speed) { m_StrafeSpeed = speed; }
    virtual void Update(const StageCollisionData& collision, float deltaTime);
    /// 被弾動作を開始する。DamageEnd を受け、吹き飛び・打ち上げ・引き寄せが終わって接地すると次の行動へ移れる。
    void OnDamaged();
    /// 今の攻撃をやめて崩れた状態に入る。seconds は接地してから動けない秒数で、その間に被弾しても縮まらない。
    void StartVulnerable(float seconds);
    /// 死亡動作を開始する。DeathRemove の通知で削除を予約する。
    void OnDeath();
    /// 攻撃と移動をやめて待機に戻す。被弾中と死亡中はそのまま。
    void Interrupt();
    virtual void OnAnimationEvent(const AnimationPlaybackEvent& event);

protected:
    virtual bool CanStartAttack(State state) const = 0;
    void ChangeState(State state);
    // 各状態の開始・毎フレーム・終了の処理。UpdateState は水平速度を返す。
    virtual void EnterState(State state);
    virtual DirectX::SimpleMath::Vector3 UpdateState(float deltaTime);
    virtual void ExitState(State state);
    /// 上下の速度。空なら重力に任せる。浮く型が高さを保つのに使う。
    virtual std::optional<float> GetVerticalVelocity(float deltaTime) const { (void)deltaTime; return std::nullopt; }
    /// このフレームに地面から跳ぶか。初速は移動の設定の JumpVelocity。
    virtual bool IsJumpRequested() const { return false; }
    /// 被弾の硬直が解けたか。既定では、動かされ終えて着地するまで待つ。
    virtual bool CanFinishDamage() const;
    /// 移動の最高速を、型ごとの加減速で制限する。既定ではそのまま。
    virtual float LimitMoveSpeed(float speed, const EnemyRobotActionSettings& settings) const { (void)settings; return speed; }
    DirectX::SimpleMath::Vector3 CalculateMoveVelocity(const EnemyRobotActionSettings& settings, float deltaTime);
    float GetStopDistance(const EnemyRobotActionSettings& settings) const { return m_StopDistance.value_or(settings.StopDistance); }
    void FaceMoveTarget(float maxAngle);
    // 水平方向へ、指定された角度の上限内で向きを近づける。
    void RotateToward(const DirectX::SimpleMath::Vector3& direction, float maxAngle);
    EnemyRobotBase& m_Character;
    std::optional<DirectX::SimpleMath::Vector3> m_MoveTarget;
    std::optional<float> m_StopDistance;
    std::optional<DirectX::SimpleMath::Vector3> m_MoveDirection;
    std::optional<float> m_StrafeSpeed;
    State m_State = State::Idle;
    AnimationPlaybackId m_ActionPlaybackId = 0;
    bool m_IsDamageAnimationFinished = false;
    // 崩れた状態の残り秒数。接地するまでは減らない。
    float m_VulnerableRemaining = 0.0f;
    bool m_HasVulnerableLanded = false;
};
