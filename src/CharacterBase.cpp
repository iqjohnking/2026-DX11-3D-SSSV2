#include "CharacterBase.h"

#include <algorithm>

CharacterBase::CharacterBase(int maxHealth)
    : m_MaxHealth(std::max(1, maxHealth)), m_Health(m_MaxHealth)
{
}

void CharacterBase::TakeDamage(int damage)
{
    // 無効なダメージと、無効化・削除要求済み・死亡済みの物件には反応しない。
    if (damage <= 0 || !IsAlive())
        return;
    m_Health = std::max(0, m_Health - damage);
    if (m_Health == 0)
        OnDeath();
    else
        OnDamaged();
}
