#pragma once

#include <vector>
#include "Collider.h"

class GameObjectCollection;

// 各物件が振る舞いとワールド座標の Collider を持つ。
class GameObjectBase
{
public:
    virtual ~GameObjectBase() = 0;
    GameObjectBase(const GameObjectBase&) = delete;
    GameObjectBase& operator=(const GameObjectBase&) = delete;

    virtual void Update(float deltaTime) { (void)deltaTime; }
    virtual void Draw() {}
    // 判定結果だけを通知する。移動修正やダメージは派生物件が決める。
    virtual void OnCollision(GameObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
    { (void)other; (void)ownCollider; (void)otherCollider; }

    bool IsActive() const { return m_Active && !m_DestroyRequested; }
    void SetActive(bool active) { m_Active = active; }
    bool IsDestroyRequested() const { return m_DestroyRequested; }
    std::vector<Collider>& GetColliders() { return m_Colliders; }
    const std::vector<Collider>& GetColliders() const { return m_Colliders; }

protected:
    GameObjectBase() = default;

private:
    friend class GameObjectCollection;
    std::vector<Collider> m_Colliders;
    bool m_Active = true;
    bool m_DestroyRequested = false;
};

inline GameObjectBase::~GameObjectBase() = default;
