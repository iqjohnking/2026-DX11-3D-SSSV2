#pragma once

#include <optional>

#include "Object/Character/CharacterBase.h"

// 敵キャラクターの抽象基底。共通の体力は CharacterBase を利用する。
// 攻撃や移動、外見は、具体的な敵キャラクターが実装する。
class EnemyBase : public CharacterBase
{
public:
    // 近接攻撃の命中直前に出す十字の光の予告秒数。
    static constexpr float kMeleeWarningSeconds = 0.3f;
    struct MeleeWarning
    {
        DirectX::SimpleMath::Vector3 Position;
        // 予告開始で 0、命中の瞬間に 1。
        float Progress = 0.0f;
    };
    // 予告中だけ値を返す。近接攻撃を持たない敵は返さない。
    virtual std::optional<MeleeWarning> GetMeleeWarning() const { return std::nullopt; }

    // 回避に成功した相手を、その攻撃が終わるまで命中対象から外す。
    virtual void IgnoreEvadedAttack(ColliderId, std::uint64_t) {}

protected:
    explicit EnemyBase(int maxHealth) : CharacterBase(maxHealth, Faction::Enemy) {}
};
