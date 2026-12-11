#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "Audio/AudioSource.h"
#include "Collision/CollisionEvent.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Object/Character/EnemyBase.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"
#include "Object/Character/HitTargetRecord.h"

class CharacterBase;
class EnemyRobotBase;
class GroundAttackWarning;
class ObjectBase;
struct Collider;

/// 体の周りへの放電。蓄電・放電・硬直の時間、判定の球、地面と十字の予告、充電と放電の音、放電の粒子を持つ。
/// 行動層が Begin・UpdateTimers・OnDischargeMarker・End で進め、持ち主は毎フレームの更新と衝突をここへ渡す。
/// 電極の火花のような機体ごとの見た目は持ち主が受け持つ。
class EnemyRobotElectricAttack final
{
public:
    /// UpdateTimers が行動層へ返す、放電の進み具合。
    enum class Step { Charging, StartDischarge, Recovering, Finished };

    /// 判定の球を無効の状態で持ち主へ登録する。持ち主はこの部品より長く生きる。
    explicit EnemyRobotElectricAttack(EnemyRobotBase& owner);
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    /// 設定を受け取り、放電の粒子を読む。
    bool Initialize(const EnemyRobotElectricAttackSettings& settings, std::string& error);
    /// 持ち主が世界に置かれた後で呼び、地面の予告を世界へ足す。持ち主が消えると予告も自分で外れる。
    bool CreateGroundWarning(std::string& error);
    const EnemyRobotElectricAttackSettings& GetSettings() const { return m_Settings; }

    // ===== 行動層から =====
    /// 毎フレーム、行動の状態によらず硬直の残りを減らす。
    void TickRecovery(float deltaTime);
    /// 硬直が明けていて、地上にいれば始められる。
    bool CanStart() const;
    /// 蓄電を始める。dischargeEventSeconds は放電動作の先頭から Discharge 通知までの秒数。
    void Begin(float dischargeEventSeconds);
    /// 攻撃中の毎フレーム。StartDischarge を返したフレームに行動層は放電動作を再生する。
    Step UpdateTimers(float deltaTime);
    /// 放電動作の Discharge 通知。この攻撃で初めてなら判定を開いて true。
    bool OnDischargeMarker();
    /// 攻撃の状態を抜けた。蓄電の途中で止めた場合だけ充電音を止める。放電の判定は残り時間で閉じる。
    void End();
    /// 蓄電の進み（0〜1）。蓄電中だけ値を返す。
    std::optional<float> GetChargeProgress() const;
    /// 放電の命中（Discharge 通知）までの残り秒数。放電後・攻撃外は値なし。
    std::optional<float> GetSecondsUntilDischarge() const;

    // ===== 持ち主から =====
    /// 持ち主の Update の前。判定を開いている時間を減らし、過ぎたら閉じる。
    void BeginFrame(float deltaTime);
    /// 持ち主の Update の後。十字の予告の音を一度だけ鳴らし、蓄電中は地面の予告を出す。
    void UpdatePresentation();
    /// 持ち主が無効になった。判定と粒子を消す。行動の中断は持ち主が先に行う。
    void Reset();
    std::optional<EnemyBase::CounterWarning> GetCounterWarning() const;
    /// attackId が精密回避を促す放電の判定で、放電が始まったフレームなら true。
    bool IsJustEvadeStart(ColliderId attackId) const;
    void IgnoreEvadedAttack(ColliderId attackId, std::uint64_t targetId);
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const;
    /// target は持ち主が FindHitTarget で選んだ相手。この判定でなければ何もしない。
    void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider,
        CharacterBase* target);

private:
    EnemyRobotBase& m_Owner;
    EnemyRobotElectricAttackSettings m_Settings;
    ColliderId m_ColliderId = 0;
    std::shared_ptr<GroundAttackWarning> m_GroundWarning;
    ParticleEffect m_DischargeParticles;
    AudioSource m_ChargeSound;
    // ----- 行動の時間 -----
    float m_ChargeRemainingSeconds = 0.0f;
    float m_RecoveryRemainingSeconds = 0.0f;
    float m_DischargeRemainingSeconds = 0.0f;
    bool m_IsCharging = false;
    bool m_IsDischargeAnimationStarted = false;
    bool m_HasDischarged = false;
    // ----- 判定 -----
    float m_ActiveRemainingSeconds = 0.0f;
    bool m_HasDischargedThisFrame = false;
    // 精密回避でこの放電を躱した相手。放電ごとに消す。
    HitTargetRecord m_EvadedTargets;
    bool m_HasHit = false;
    bool m_HasPlayedCounterWarning = false;
    // 放電前の中断時だけ充電音を止める。
    bool m_IsChargeSoundActive = false;
};
