#pragma once

#include <vector>
#include "Collider.h"

class GameObjectCollection;
class ObjectBase;

// SceneBase 内の Collider を収集し、幾何判定と通知を行う。
class CollisionSystem final
{
public:
    explicit CollisionSystem(GameObjectCollection& objects) : m_Objects(objects) {}
    CollisionSystem(const CollisionSystem&) = delete;
    CollisionSystem& operator=(const CollisionSystem&) = delete;

    void Update();
    std::vector<ObjectBase*> Overlap(const Collider& collider, const ObjectBase* ignored = nullptr) const;

private:
    struct Entry
    {
        ObjectBase* Owner;
        Collider Shape;
    };
    std::vector<Entry> CollectColliders() const;
    GameObjectCollection& m_Objects;
};
