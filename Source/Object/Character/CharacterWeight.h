#pragma once

#include "Collision/AttackSettings.h"

/// 体の重さ。被弾の反応と、キャラクター同士の押し合いの両方で使う。None〜Heavy は HitStrength と同じ段階で、SuperHeavy はどの攻撃にも反応しない。
enum class CharacterWeight { None, Light, Medium, Heavy, SuperHeavy };

/// 被弾で入る状態。None は閃光とダメージだけ、Stagger は行動の中断、Launch は撃ち飛ばし。
enum class HitReaction { None, Stagger, Launch };

/// 衝撃力と重さから被弾の状態を決める唯一の規則。どれだけ動くかは、攻撃ごとの AttackSettings が決める。
inline HitReaction GetHitReaction(HitStrength strength, CharacterWeight weight)
{
    const int advantage = static_cast<int>(strength) - static_cast<int>(weight);
    if (strength == HitStrength::None || advantage < 0) return HitReaction::None;

    // 撃ち飛ばせるのは Heavy だけ。同じ重さの相手には中断までに留まる。
    return (strength == HitStrength::Heavy && advantage > 0) ? HitReaction::Launch : HitReaction::Stagger;
}
