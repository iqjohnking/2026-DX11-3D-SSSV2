#pragma once

#include <vector>
#include "Collider.h"

class GameObjectCollection;
class GameObjectBase;

// SceneBase 内の Collider を収集し、幾何判定と通知を行う。
class CollisionSystem final
{
public:
    explicit CollisionSystem(GameObjectCollection& objects) : m_Objects(objects) {}
    CollisionSystem(const CollisionSystem&) = delete;
    CollisionSystem& operator=(const CollisionSystem&) = delete;

    void Update();
    std::vector<GameObjectBase*> Overlap(const Collider& collider, const GameObjectBase* ignored = nullptr) const;

private:
    struct Entry
    {
        GameObjectBase* Owner;
        Collider Shape;
    };
    std::vector<Entry> CollectColliders() const;
    GameObjectCollection& m_Objects;
};
