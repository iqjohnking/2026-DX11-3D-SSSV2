#pragma once

#include "PlayableCharacterBase.h"
#include "LucianDrone.h"
#include "LucianSword.h"

class GameObjectCollection;

// Lucian 本体。操作と行動の判断を担当し、専用の武器を直接所有する。
class LucianCharacter final : public PlayableCharacterBase
{
public:
    // objects は所属シーンの集合。Lucian が破棄されるまで有効でなければならない。
    LucianCharacter(int maxHealth, GameObjectCollection& objects);
    void Update(float deltaTime) override;
    void Draw() override;
    void FireDrone();
    void AttackWithSword();

protected:
    void OnDeath() override;

private:
    // 集合の所有権は持たない。発射した弾の登録先としてだけ利用する。
    GameObjectCollection& m_Objects;
    // 武器は Lucian と同じ寿命を持つ。Game や共通キャラクター基底には置かない。
    LucianDrone m_Drone;
    LucianSword m_Sword;
};
