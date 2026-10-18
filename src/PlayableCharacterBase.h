#pragma once

#include "CharacterBase.h"

// プレイヤーが操作するキャラクターの抽象基底。
// 入力に対する行動と外見は、具体的なキャラクターが実装する。
class PlayableCharacterBase : public CharacterBase
{
public:
    void SetInputEnabled(bool enabled) { m_InputEnabled = enabled; }
    bool IsInputEnabled() const { return m_InputEnabled; }
    DirectX::SimpleMath::Vector3 GetMoveDirection() const;

protected:
    explicit PlayableCharacterBase(int maxHealth) : CharacterBase(maxHealth, Faction::Ally) {}
private:
    bool m_InputEnabled = true;
};
