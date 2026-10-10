#pragma once

#include "CharacterBase.h"

// プレイヤーが操作するキャラクターの抽象基底。
// 入力に対する行動と外見は、具体的なキャラクターが実装する。
class PlayableCharacterBase : public CharacterBase
{
protected:
    explicit PlayableCharacterBase(int maxHealth) : CharacterBase(maxHealth) {}
};
