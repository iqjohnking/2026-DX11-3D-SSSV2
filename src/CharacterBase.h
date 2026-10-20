#pragma once

#include "ObjectBase.h"
#include "CharacterMovementComponent.h"

// 操作キャラクターと NPC が共用する体力と生死判定を扱う。
// 座標と Collider は ObjectBase が持ち、外見と行動は具体的なキャラクターが決める。
class CharacterBase : public ObjectBase
{
public:
    enum class Faction { Neutral, Ally, Enemy };
    Faction GetFaction() const { return m_Faction; }
    void SetFaction(Faction faction) { m_Faction = faction; }
    // 中立は敵対しない。操作方法や派生型ではなく、所属で敵味方を判定する。
    bool IsEnemyOf(const CharacterBase& other) const
    {
        return m_Faction != Faction::Neutral && other.m_Faction != Faction::Neutral &&
            m_Faction != other.m_Faction;
    }
    int GetHealth() const { return m_Health; }
    int GetMaxHealth() const { return m_MaxHealth; }
    bool IsAlive() const { return IsActive() && m_Health > 0; }
    void TakeDamage(int damage);
    void TakeHit(const HitInfo& hit);
    CharacterMovementComponent& GetMovement() { return m_Movement; }
    const CharacterMovementComponent& GetMovement() const { return m_Movement; }
    void Draw() override = 0;

protected:
    // 最大体力は 1 以上に補正し、初期体力を最大体力に合わせる。
    explicit CharacterBase(int maxHealth, Faction faction = Faction::Neutral);
    // 資料檔から読んだ最大体力を初期化時に設定し、体力も最大に戻す。
    void ResetMaxHealth(int maxHealth);
    // 体力が 0 になった時だけ通知する。演出や物件の削除要求は派生側が決める。
    virtual void OnDeath() = 0;
    // 生存中の有効な被弾だけ通知する。硬直や演出が不要なら何もしない。
    virtual void OnDamaged() {}
    // 反応を受け入れるかは派生側で上書きできる。既定処理は特定の攻撃者を参照しない。
    virtual void ApplyHitReaction(const HitInfo& hit);
    void UpdateHitReaction(float deltaTime);
    DirectX::SimpleMath::Matrix GetHitModelWorld() const;

private:
    CharacterMovementComponent m_Movement;
    Vector3 m_ShakeDirection{};
    float m_ShakeDistance = 0.0f;
    float m_ShakeSeconds = 0.0f;
    float m_ShakeRemaining = 0.0f;
    Faction m_Faction;
    int m_MaxHealth;
    int m_Health;
};
