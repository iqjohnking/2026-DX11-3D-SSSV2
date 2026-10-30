#pragma once

#include "Object/Character/CharacterBase.h"

// 敵キャラクターの抽象基底。共通の体力は CharacterBase を利用する。
// 攻撃や移動、外見は、具体的な敵キャラクターが実装する。
class EnemyBase : public CharacterBase
{
protected:
    explicit EnemyBase(int maxHealth) : CharacterBase(maxHealth, Faction::Enemy) {}
};
