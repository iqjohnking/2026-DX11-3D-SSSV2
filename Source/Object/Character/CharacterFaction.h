#pragma once

/// キャラクターと弾で共有する所属。
enum class CharacterFaction { Neutral, Ally, Enemy };

/// 敵味方の唯一の規則。中立はどちらとも敵対せず、異なる所属同士だけが敵対する。
/// キャラクターを持たない弾も、発射者の所属でこの規則を使う。
inline bool IsHostile(CharacterFaction a, CharacterFaction b)
{
    return a != CharacterFaction::Neutral && b != CharacterFaction::Neutral && a != b;
}
