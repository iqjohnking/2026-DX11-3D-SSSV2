#pragma once

#include <optional>
#include <span>
#include <SimpleMath.h>

#include "Collision/CollisionEvent.h"
#include "Object/Character/EnemyBase.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"

class CharacterBase;
class EnemyRobotBase;
struct Collider;
struct StageCollisionData;

/// 踏み切って前へ跳び、両足で蹴る攻撃。溜め・空中・着地後の硬直の進み、水平の移動、足先の判定、十字の予告を持つ。
/// 上下の動きは重力に任せ、動作には高さを含めない。足場の外へ出ない距離だけ跳ぶ。
/// 行動層が Begin・TakeOff・StartHit・EndHit・Update・End で進め、持ち主は毎フレームの更新と衝突をここへ渡す。
class EnemyRobotJumpKick final
{
public:
    /// Update が行動層へ返す、蹴りの進み具合。
    enum class Step { Continue, Cancelled, Landed, Finished };

    /// 判定の球を無効の状態で持ち主へ登録する。持ち主はこの部品より長く生きる。
    explicit EnemyRobotJumpKick(EnemyRobotBase& owner);
    void Initialize(const EnemyRobotJumpKickSettings& settings) { m_Settings = settings; }

    // ===== AI から =====
    /// 今の場所から targetPosition（足元）へ跳んで、足場から落ちずに足が届くか。
    bool CanReach(const StageCollisionData& collision, const DirectX::SimpleMath::Vector3& targetPosition) const;

    // ===== 行動層から =====
    /// 毎フレーム、行動の状態によらず次に蹴れるまでの残りを減らす。
    void TickCooldown(float deltaTime);
    /// 前の蹴りから間が空いていて、地上にいれば始められる。
    bool CanStart() const;
    /// 溜めを始める。kickEventSeconds は蹴りの動作の先頭から KickStart 通知までの秒数。
    void Begin(float kickEventSeconds);
    /// Takeoff 通知。正面へ、標的の位置か足場の縁の手前まで跳ぶ。以後は向きを変えない。
    void TakeOff(const std::optional<DirectX::SimpleMath::Vector3>& targetPosition);
    /// KickStart と KickEnd の通知。空中にいる間だけ判定を開く。
    void StartHit();
    void EndHit();
    /// 標的を向き直してよいか。溜めの間だけ true。
    bool CanTurn() const { return m_Phase == Phase::Windup; }
    /// 踏み切るフレームだけ true。移動へジャンプを要求する。
    bool IsJumpRequested() const { return m_Phase == Phase::TakingOff; }
    /// 空中の水平速度。合計が踏み切りで決めた距離を超えないよう、進んだ分を差し引く。
    DirectX::SimpleMath::Vector3 ConsumeMoveVelocity(float deltaTime);
    /// 移動の後に毎フレーム呼ぶ。Landed を返したフレームに行動層は着地の動作を再生する。
    Step Update(float deltaTime);
    /// 攻撃の状態を抜けた。途中で止めた場合も判定を閉じる。
    void End();

    // ===== 持ち主から =====
    /// 持ち主の Update の前。
    void BeginFrame() { m_HasHitStartedThisFrame = false; }
    /// 持ち主の Update の後。十字の予告の音を一度だけ鳴らす。
    void UpdatePresentation();
    std::optional<EnemyBase::CounterWarning> GetCounterWarning() const;
    /// attackId が精密回避を促す蹴りの判定で、判定を開いたフレームなら true。
    bool IsJustEvadeStart(ColliderId attackId) const;
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const;
    /// target は持ち主が FindHitTarget で選んだ相手。この判定でなければ何もしない。
    void OnCollision(ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider, CharacterBase* target);

private:
    enum class Phase { None, Windup, TakingOff, Airborne, Recovery };
    bool IsInAir() const { return m_Phase == Phase::TakingOff || m_Phase == Phase::Airborne; }
    // direction（水平の単位方向）へ distance まで跳ぶ時に、足元と同じ高さの床が続いている距離。軌道の区域では経路に沿って調べる。
    float FindFloorDistance(const StageCollisionData& collision, const DirectX::SimpleMath::Vector3& direction, float distance) const;
    void UpdateHitbox();

    EnemyRobotBase& m_Owner;
    EnemyRobotJumpKickSettings m_Settings;
    ColliderId m_ColliderId = 0;
    // ----- 行動の時間 -----
    Phase m_Phase = Phase::None;
    float m_SecondsUntilKick = 0.0f;
    float m_RecoveryRemainingSeconds = 0.0f;
    float m_CooldownRemainingSeconds = 0.0f;
    // ----- 空中の移動 -----
    DirectX::SimpleMath::Vector3 m_Direction{};
    float m_MoveSpeed = 0.0f;
    float m_RemainingDistance = 0.0f;
    // ----- 判定 -----
    bool m_HasHitStartedThisFrame = false;
    bool m_HasHit = false;
    bool m_HasPlayedCounterWarning = false;
};
