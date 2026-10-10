#include "CollisionSystem.h"

#include <algorithm>
#include "GameObjectCollection.h"

namespace
{
    const CollisionPair* FindPair(const std::vector<CollisionPair>& pairs, const CollisionPair& target)
    {
        const auto found = std::find_if(pairs.begin(), pairs.end(), [&](const CollisionPair& pair)
        {
            // 収集順序が変わっても同じ組み合わせを追跡する。
            const bool same = pair.ObjectA == target.ObjectA && pair.ObjectB == target.ObjectB &&
                              pair.ColliderA == target.ColliderA && pair.ColliderB == target.ColliderB;
            const bool reversed = pair.ObjectA == target.ObjectB && pair.ObjectB == target.ObjectA &&
                                  pair.ColliderA == target.ColliderB && pair.ColliderB == target.ColliderA;
            return (same || reversed) && pair.Trigger == target.Trigger;
        });
        return found != pairs.end() ? &*found : nullptr;
    }
}

std::vector<CollisionSystem::Entry> CollisionSystem::CollectColliders() const
{
    std::vector<Entry> entries;
    for (const auto& object : m_Objects.GetObjects())
    {
        if (!object->IsActive()) continue;
        for (const auto& collider : object->GetColliders())
            if (collider.Enabled && collider.type != ColliderType::None)
                entries.push_back({object->GetId(), collider.GetId(), collider});
    }
    return entries;
}

bool CollisionSystem::IsCurrentPairEnabled(const CollisionPair& pair) const
{
    const auto* a = m_Objects.FindObject(pair.ObjectA);
    const auto* b = m_Objects.FindObject(pair.ObjectB);
    if (!a || !b || !a->IsActive() || !b->IsActive()) return false;
    const auto* colliderA = a->FindCollider(pair.ColliderA);
    const auto* colliderB = b->FindCollider(pair.ColliderB);
    return colliderA && colliderB && colliderA->Enabled && colliderB->Enabled &&
           colliderA->type != ColliderType::None && colliderB->type != ColliderType::None &&
           (colliderA->IsTrigger() || colliderB->IsTrigger()) == pair.Trigger;
}

void CollisionSystem::Notify(CollisionPair& pair, EventType event)
{
    const auto notifySide = [&](bool first)
    {
        // 回呼で物件や Collider が無効化されるため、通知ごとに Id を解決する。
        if (event != EventType::Exit && !IsCurrentPairEnabled(pair)) return;
        ObjectBase* receiver = m_Objects.FindObject(first ? pair.ObjectA : pair.ObjectB);
        if (!receiver || !receiver->IsActive()) return;
        bool& notified = first ? pair.NotifiedA : pair.NotifiedB;
        if (event == EventType::Exit && !notified) return;
        const EventType sideEvent = event == EventType::Exit ? EventType::Exit :
                                    (notified ? EventType::Stay : EventType::Enter);
        notified = event != EventType::Exit;
        const auto otherId = first ? pair.ObjectB : pair.ObjectA;
        ObjectBase* other = m_Objects.FindObject(otherId);
        const CollisionEvent data{other, otherId,
            first ? pair.ColliderA : pair.ColliderB, first ? pair.ColliderB : pair.ColliderA,
            first ? pair.ShapeA : pair.ShapeB, first ? pair.ShapeB : pair.ShapeA};
        if (pair.Trigger)
        {
            switch (sideEvent)
            {
            case EventType::Enter: receiver->OnTriggerEnter(data); break;
            case EventType::Stay: receiver->OnTriggerStay(data); break;
            case EventType::Exit: receiver->OnTriggerExit(data); break;
            }
        }
        else
        {
            switch (sideEvent)
            {
            case EventType::Enter: receiver->OnCollisionEnter(data); break;
            case EventType::Stay: receiver->OnCollisionStay(data); break;
            case EventType::Exit: receiver->OnCollisionExit(data); break;
            }
        }
    };
    notifySide(true);
    notifySide(false);
}

void CollisionSystem::Update()
{
    // 通知から同じシステムを再更新すると配列が壊れるため、入れ子の呼出しは無視する。
    if (m_Updating) return;
    m_Updating = true;
    struct UpdateGuard { bool& Flag; ~UpdateGuard() { Flag = false; } } guard{m_Updating};
    auto previousPairs = std::move(m_Pairs);
    m_Pairs.clear();
    // 通知中の変更が今回の幾何判定を変えないよう、形状を写してから判定する。
    const auto entries = CollectColliders();
    for (std::size_t first = 0; first < entries.size(); ++first)
    {
        for (std::size_t second = first + 1; second < entries.size(); ++second)
        {
            const auto& a = entries[first];
            const auto& b = entries[second];
            if (a.Object == b.Object || !CheckCollision(a.Shape, b.Shape)) continue;
            m_Pairs.push_back({a.Object, b.Object, a.Id, b.Id, a.Shape, b.Shape,
                               a.Shape.IsTrigger() || b.Shape.IsTrigger()});
        }
    }
    // Trigger への切替も、古い接触の Exit を通知してから新しい Enter を通知する。
    for (auto& pair : previousPairs)
        if (!FindPair(m_Pairs, pair)) Notify(pair, EventType::Exit);
    for (auto& pair : m_Pairs)
    {
        if (const auto* previous = FindPair(previousPairs, pair))
        {
            const bool sameOrder = previous->ObjectA == pair.ObjectA && previous->ColliderA == pair.ColliderA;
            pair.NotifiedA = sameOrder ? previous->NotifiedA : previous->NotifiedB;
            pair.NotifiedB = sameOrder ? previous->NotifiedB : previous->NotifiedA;
        }
        Notify(pair, EventType::Enter);
    }
}

std::vector<ObjectBase*> CollisionSystem::Overlap(const Collider& collider, const ObjectBase* ignored,
                                                 bool includeTriggers) const
{
    std::vector<ObjectBase*> result;
    if (!collider.Enabled) return result;
    for (const auto& entry : CollectColliders())
    {
        ObjectBase* owner = m_Objects.FindObject(entry.Object);
        if (owner != ignored && (includeTriggers || !entry.Shape.IsTrigger()) &&
            CheckCollision(collider, entry.Shape) &&
            std::find(result.begin(), result.end(), owner) == result.end())
            result.push_back(owner);
    }
    return result;
}
