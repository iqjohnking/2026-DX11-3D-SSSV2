#pragma once

#include "ObjectBase.h"
#include "CharacterMovementComponent.h"

// 操作キャラクターと NPC が共用する体力と生死判定を扱う。
// 座標と Collider は ObjectBase が持ち、外見と行動は具体的なキャラクターが決める。
class CharacterBase : public ObjectBase
{
public:
    int GetHealth() const { return m_Health; }
    int GetMaxHealth() const { return m_MaxHealth; }
    bool IsAlive() const { return IsActive() && m_Health > 0; }
    void TakeDamage(int damage);
    CharacterMovementComponent& GetMovement() { return m_Movement; }
    const CharacterMovementComponent& GetMovement() const { return m_Movement; }
    void Draw() override = 0;

protected:
    // 最大体力は 1 以上に補正し、初期体力を最大体力に合わせる。
    explicit CharacterBase(int maxHealth);
    // 体力が 0 になった時だけ通知する。演出や物件の削除要求は派生側が決める。
    virtual void OnDeath() = 0;
    // 生存中の有効な被弾だけ通知する。硬直や演出が不要なら何もしない。
    virtual void OnDamaged() {}

private:
    CharacterMovementComponent m_Movement;
    int m_MaxHealth;
    int m_Health;
};
