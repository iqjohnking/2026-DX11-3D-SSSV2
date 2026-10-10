#pragma once

#include "CharacterBase.h"

// AI やスクリプトで行動するキャラクターの抽象基底。
// 行動や対象の管理は、具体的な NPC の実装時に追加する。
class NPCBase : public CharacterBase
{
protected:
    explicit NPCBase(int maxHealth) : CharacterBase(maxHealth) {}
};
