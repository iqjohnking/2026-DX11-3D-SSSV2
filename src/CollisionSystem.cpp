#include "CollisionSystem.h"

#include <algorithm>
#include "GameObjectCollection.h"

std::vector<CollisionSystem::Entry> CollisionSystem::CollectColliders() const
{
    std::vector<Entry> entries;
    for (const auto& object : m_Objects.GetObjects())
    {
        if (!object->IsActive())
            continue;
        for (const auto& collider : object->GetColliders())
            if (collider.Enabled && collider.type != ColliderType::None)
                entries.push_back({ object.get(), collider });
    }
    return entries;
}
void CollisionSystem::Update()
{
    // 通知中に物件が Collider を変更しても、今回の判定は同じスナップショットを使う。
    const auto entries = CollectColliders();
    for (std::size_t first = 0; first < entries.size(); ++first)
    {
        for (std::size_t second = first + 1; second < entries.size(); ++second)
        {
            const auto& a = entries[first];
            const auto& b = entries[second];
            if (a.Owner == b.Owner || !a.Owner->IsActive() || !b.Owner->IsActive())
                continue;
            if (!CheckCollision(a.Shape, b.Shape))
                continue;
            a.Owner->OnCollision(*b.Owner, a.Shape, b.Shape);
            if (a.Owner->IsActive() && b.Owner->IsActive())
                b.Owner->OnCollision(*a.Owner, b.Shape, a.Shape);
        }
    }
}
std::vector<GameObjectBase*> CollisionSystem::Overlap(const Collider& collider, const GameObjectBase* ignored) const
{
    std::vector<GameObjectBase*> result;
    if (!collider.Enabled)
        return result;
    for (const auto& entry : CollectColliders())
        if (entry.Owner != ignored && CheckCollision(collider, entry.Shape) &&
            std::find(result.begin(), result.end(), entry.Owner) == result.end())
            result.push_back(entry.Owner);
    return result;
}
