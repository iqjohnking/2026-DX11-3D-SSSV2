#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include "Object/ObjectBase.h"
#include "Object/Character/CharacterFaction.h"
#include "Object/Character/CharacterMovementComponent.h"

// 操作キャラクターと NPC が共用する体力と生死判定を扱う。
// 座標と Collider は ObjectBase が持ち、外見と行動は具体的なキャラクターが決める。
struct HitInfo;
struct FootprintStepSettings;
class FootprintMap;

/// 体力、所属、被弾処理と移動をキャラクター間で共用する抽象基底。
class CharacterBase : public ObjectBase
{
public:
    using Faction = CharacterFaction;
    Faction GetFaction() const { return m_Faction; }
    /// 操作方法や派生型ではなく、所属で敵味方を判定する。規則は IsHostile。
    bool IsEnemyOf(const CharacterBase& other) const { return IsHostile(m_Faction, other.m_Faction); }
    int GetHealth() const { return m_Health; }
    int GetMaxHealth() const { return m_MaxHealth; }
    bool IsAlive() const { return IsActive() && m_Health > 0; }
    void TakeHit(const HitInfo& hit);
    /// 感知の判定に触れた弾を、すり抜けさせずに消すか。通知の後に弾の側が調べる。
    virtual bool IsBulletBlocked() const { return false; }
    /// 攻撃によらず体力を 0 にして倒す。世界の外へ落ちた時に使う。倒れた後の流れは被弾で倒れた時と同じ。
    void Kill();
    /// 有効な被弾を体力へ反映した後に呼ばれる通知。受け取る側（カメラの揺れなど）は外から接続し、基底は相手を知らない。
    using HitListener = std::function<void(const CharacterBase&, const HitInfo&)>;
    void SetHitListener(HitListener listener) { m_HitListener = std::move(listener); }
    virtual bool IsFootstepTimed() const { return false; }
    /// 移動後の接地点で、そのフレームの足踏みイベントを処理する。
    virtual void HandleFootsteps(const Vector3&, const FootprintStepSettings&, FootprintMap*) {}
    virtual bool IsSlideFootprintAction() const { return false; }
    /// 足跡の処理に渡す接地の種類。着地と地面を蹴り出したときを区別する。
    enum class FootprintContact { Landing, PushOff };
    virtual bool HasFootprintPushOffThisFrame() const { return false; }
    virtual float GetDashFootContactSpacing() const { return 0.0f; }
    virtual void OnFootprintContact(const DirectX::SimpleMath::Vector3&, FootprintContact) {}
    CharacterMovementComponent& GetMovement() { return m_Movement; }
    const CharacterMovementComponent& GetMovement() const { return m_Movement; }
    /// 被弾の状態を決める時の重さ。既定は設定のまま。行動によって踏ん張る種類は上書きする。
    virtual CharacterWeight GetHitWeight() const { return m_Movement.GetSettings().Weight; }
    /// 相手の攻撃による打ち上げ。strength で Launch になる時だけ浮き、OnMovedByAttack を呼ぶ。
    void StartLift(HitStrength strength, float height, float riseSeconds, float holdSeconds = 0.0f);
    virtual void StopLift() { m_Movement.StopLift(); }
    /// 相手の攻撃による引き寄せ。strength で Launch になる時だけ、displacement（ワールド座標の変位）だけ動き、OnMovedByAttack を呼ぶ。
    void StartPull(HitStrength strength, const Vector3& displacement, float seconds);
    /// 衝突通知後の押し戻しを反映する。実際の移動量でカプセル・円柱・球をずらし、派生側へ補正後の通知を送る。
    void ApplyBodyPush(const Vector3& displacement, const StageCollisionData& collision);
    void Draw() override = 0;

protected:
    // 最大体力は 1 以上に補正し、初期体力を最大体力に合わせる。
    explicit CharacterBase(int maxHealth, Faction faction = Faction::Neutral);
    // 設定ファイルから読んだ最大体力を初期化時に設定し、体力も最大に戻す。
    void ResetMaxHealth(int maxHealth);
    // 体力が 0 になった時だけ通知する。演出やオブジェクトの削除要求は派生側が決める。
    virtual void OnDeath() = 0;
    virtual void OnBodyPushed() {}
    // 相手の攻撃で動かされ始めた時（打ち上げ・引き寄せ）に必ず呼ぶ。行動を中断するかは派生側が決める。既定では移動だけが変わる。
    virtual void OnMovedByAttack() {}
    // 有効な被弾ごとに、体力を減らす前に一度だけ呼ぶ。被弾の反応はこの一つで受ける。
    // survived は被弾後も生存する場合に true。死亡する被弾では OnDeath が続けて呼ばれる。
    // 既定は揺れと移動の開始だけで、特定の攻撃者を参照しない。派生側は基底を呼んでから固有の反応を足す。
    virtual void ApplyHitReaction(const HitInfo& hit, bool isSurvived);
    // 攻撃を防いだ時は、それでも通るダメージを返す。防がなければ空。防いだ攻撃は ApplyHitReaction と被弾の通知を起こさない。
    // 被弾の反応より先に、有効な攻撃ごとに一度だけ呼ぶ。防いだ側の演出もこの中で始める。
    virtual std::optional<int> GuardHit(const HitInfo&) { return std::nullopt; }
    void UpdateHitReaction(float deltaTime);
    DirectX::SimpleMath::Matrix GetHitModelWorld() const;
    // 自分の攻撃判定が相手の受擊判定に触れた時、相手が生きている敵キャラクターならその相手を返す。
    // 自分が死んでいる、判定の種類が違う、味方や物体に触れた場合は nullptr。攻撃ごとの条件は呼び出し側が足す。
    CharacterBase* FindHitTarget(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider) const;

private:
    CharacterMovementComponent m_Movement;
    Vector3 m_ShakeDirection{};
    float m_ShakeDistance = 0.0f;
    float m_ShakeSeconds = 0.0f;
    float m_ShakeRemaining = 0.0f;
    HitListener m_HitListener;
    Faction m_Faction;
    int m_MaxHealth;
    // 構築時に m_MaxHealth の値で初期化するため、その後に宣言する。
    int m_Health;
};
