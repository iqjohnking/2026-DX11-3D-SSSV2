#pragma once

#include <optional>

#include "Object/Character/CharacterBase.h"
#include "Object/Character/CounterWarningSettings.h"

/// 敵キャラクターの抽象基底。共通の体力は CharacterBase を利用する。
/// 攻撃や移動、外見は、具体的な敵キャラクターが実装する。
class EnemyBase : public CharacterBase
{
public:
    /// 攻撃の命中直前に出す十字の予告。秒数と種類は各攻撃の設定が決める。
    struct CounterWarning
    {
        DirectX::SimpleMath::Vector3 Position;
        /// 予告開始を 0、命中予定の時刻を 1 とする進み具合。
        float Progress = 0.0f;
        CounterWarningType Type = CounterWarningType::JustEvade;
    };
    /// 予告中だけ値を返す。予告する攻撃を持たない敵は返さない。
    virtual std::optional<CounterWarning> GetCounterWarning() const { return std::nullopt; }

    /// 派生側が対応する攻撃について、回避に成功した相手を命中対象から外す。既定では何もしない。
    virtual void IgnoreEvadedAttack(ColliderId, std::uint64_t) {}
    /// attackId が精密回避を促す攻撃の判定で、その攻撃が始まったフレームなら true。既定では持たない。
    virtual bool IsJustEvadeAttackStart(ColliderId) const { return false; }

protected:
    explicit EnemyBase(int maxHealth) : CharacterBase(maxHealth, Faction::Enemy) {}
};
