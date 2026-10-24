#include "CollisionSystem.h"

#include <algorithm>
#include <limits>
#include "ObjectManager.h"

namespace
{
    const CollisionPair* FindPair(const std::vector<CollisionPair>& pairs, const CollisionPair& target)
    {
        const auto found = std::find_if(
            pairs.begin(),
            pairs.end(),
            [&](const CollisionPair& pair)
        {
            // 収集順序が変わっても同じ組み合わせを追跡する。
            const bool same = pair.ObjectA == target.ObjectA && pair.ObjectB == target.ObjectB &&
                              pair.ColliderA == target.ColliderA && pair.ColliderB == target.ColliderB;
            const bool reversed = pair.ObjectA == target.ObjectB && pair.ObjectB == target.ObjectA &&
                                  pair.ColliderA == target.ColliderB && pair.ColliderB == target.ColliderA;
            return (same || reversed) && pair.Trigger == target.Trigger;
        });
        return (found != pairs.end()) ? &*found : nullptr;
    }
}

std::shared_ptr<CollisionSystem> CollisionSystem::GetInstance()
{
    static const auto instance = std::shared_ptr<CollisionSystem>(
        new CollisionSystem(*ObjectManager::GetInstance()));
    return instance;
}

void CollisionSystem::Clear()
{
    m_Pairs.clear();
    m_SweptAttacks.clear();
}

std::vector<CollisionSystem::Entry> CollisionSystem::CollectColliders() const
{
    std::vector<Entry> entries;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive()) continue;
        for (const Collider& collider : object->GetColliders())
            if (collider.Enabled && collider.type != ColliderType::None)
                entries.push_back({object->GetId(), collider.GetId(), collider});
    }
    return entries;
}

void CollisionSystem::Notify(CollisionPair& pair, CollisionEventType type, ObjectBase& receiver, ObjectBase* other, bool first)
{
    bool& notified = first ? pair.NotifiedA : pair.NotifiedB;
    if (type == CollisionEventType::Exit && !notified) return;
    const CollisionEventType sideType = (type == CollisionEventType::Exit) ? CollisionEventType::Exit :
                                       (notified ? CollisionEventType::Stay : CollisionEventType::Enter);
    notified = type != CollisionEventType::Exit;
    const CollisionEvent data{other, first ? pair.ObjectB : pair.ObjectA,
        first ? pair.ColliderA : pair.ColliderB, first ? pair.ColliderB : pair.ColliderA,
        first ? pair.ShapeA : pair.ShapeB, first ? pair.ShapeB : pair.ShapeA, sideType, pair.HitT};
    // 採用済みの通知は、先の回呼による無効化・削除要求で取り消さない。
    if (pair.Trigger)
    {
        switch (sideType)
        {
        case CollisionEventType::Enter: receiver.OnTriggerEnter(data); break;
        case CollisionEventType::Stay: receiver.OnTriggerStay(data); break;
        case CollisionEventType::Exit: receiver.OnTriggerExit(data); break;
        }
    }
    else
    {
        switch (sideType)
        {
        case CollisionEventType::Enter: receiver.OnCollisionEnter(data); break;
        case CollisionEventType::Stay: receiver.OnCollisionStay(data); break;
        case CollisionEventType::Exit: receiver.OnCollisionExit(data); break;
        }
    }
}

void CollisionSystem::SubmitSweptAttack(SweptAttack attack)
{
    // Update 中の追加は次のフレームへ回す。射手は Update より前に提出する。
    m_SweptAttacks.push_back(std::move(attack));
}

void CollisionSystem::Update()
{
    // 通知から同じシステムを再更新すると配列が壊れるため、入れ子の呼出しは無視する。
    if (m_Updating) return;
    m_Updating = true;
    struct UpdateGuard { bool& Flag; ~UpdateGuard() { Flag = false; } } guard{m_Updating};
    const std::vector<SweptAttack> sweeps = std::move(m_SweptAttacks);
    m_SweptAttacks.clear();
    std::vector<CollisionPair> previousPairs = std::move(m_Pairs);
    m_Pairs.clear();
    // 通知中の変更が今回の幾何判定を変えないよう、形状を写してから判定する。
    const std::vector<CollisionSystem::Entry> entries = CollectColliders();
    const auto sweptId = [&](ColliderId id)
    { return std::any_of(sweeps.begin(), sweeps.end(), [id](const SweptAttack& sweep) { return sweep.Id == id; }); };
    for (std::size_t first = 0; first < entries.size(); ++first)
    {
        for (std::size_t second = first + 1; second < entries.size(); ++second)
        {
            const CollisionSystem::Entry& a = entries[first];
            const CollisionSystem::Entry& b = entries[second];
            if (a.Object == b.Object || sweptId(a.Id) || sweptId(b.Id) || !CheckCollision(a.Shape, b.Shape)) continue;
            m_Pairs.push_back({a.Object, b.Object, a.Id, b.Id, a.Shape, b.Shape,
                               a.Shape.IsTrigger() || b.Shape.IsTrigger()});
        }
    }
    // 物件の最終位置が揃ってから、弾の移動区間を同じ接触一覧へ加える。
    for (const SweptAttack& sweep : sweeps)
    {
        if (sweep.OwnerObjectId != 0)
        {
            const ObjectBase* owner = m_Objects.FindObject(sweep.OwnerObjectId);
            if (!owner || !owner->IsActive()) continue;
        }
        float stageT = 1.0f;
        const bool hitStage = RaycastStage(sweep.Path, stageT);
        for (const Entry& target : entries)
        {
            if (target.Object == sweep.OwnerObjectId ||
                (target.Shape.kind != ColliderKind::Hurt && target.Shape.kind != ColliderKind::Sensor)) continue;
            const ObjectBase* object = m_Objects.FindObject(target.Object);
            if (!object || !sweep.CanHit || !sweep.CanHit(*object, target.Shape)) continue;
            float hitT = 1.0f;
            bool hit = false;
            switch (target.Shape.type)
            {
            case ColliderType::Sphere:
            {
                CollisionBoundingSphere bounds = target.Shape.sphere;
                bounds.Radius += sweep.Radius;
                hit = CollisionSegmentSphere(sweep.Path, bounds, &hitT);
                break;
            }
            case ColliderType::Capsule:
            {
                BoundingCapsule bounds = target.Shape.capsule;
                bounds.Radius += sweep.Radius;
                hit = CollisionSegmentCapsule(sweep.Path, bounds, &hitT);
                break;
            }
            case ColliderType::Cylinder:
            {
                BoundingCylinder bounds = target.Shape.cylinder;
                bounds.Radius += sweep.Radius;
                bounds.Height += sweep.Radius * 2.0f;
                hit = CollisionSegmentCylinder(sweep.Path, bounds, &hitT);
                break;
            }
            default: break;
            }
            if (!hit || (hitStage && hitT >= stageT)) continue;
            Collider attack;
            attack.type = ColliderType::Sphere;
            attack.kind = ColliderKind::Attack;
            attack.Attack = sweep.Attack;
            attack.sphere = {Vector3::Lerp(sweep.Path.StartPoint, sweep.Path.EndPoint, hitT), sweep.Radius};
            m_Pairs.push_back({sweep.OwnerObjectId, target.Object, sweep.Id, target.Id, attack, target.Shape,
                target.Shape.IsTrigger(), false, false, true, hitT});
        }
    }
    // この処理中だけ寿命を保持する。接触履歴には所有権を残さない。
    const std::span<const std::shared_ptr<ObjectBase>> currentObjects = m_Objects.GetObjects();
    const std::vector<std::shared_ptr<ObjectBase>> objects(currentObjects.begin(), currentObjects.end());
    struct PendingPair
    {
        CollisionPair* Pair;
        CollisionEventType Type;
        ObjectBase* ObjectA;
        ObjectBase* ObjectB;
        bool NotifyA;
        bool NotifyB;
        CollisionResponse ResponseA{};
        CollisionResponse ResponseB{};
    };
    std::vector<PendingPair> pending;
    const auto queuePair = [&](CollisionPair& pair, CollisionEventType type)
    {
        ObjectBase* a = m_Objects.FindObject(pair.ObjectA);
        ObjectBase* b = m_Objects.FindObject(pair.ObjectB);
        // 通知対象も回呼前に確定する。Exit の相手は既に削除されている場合がある。
        pending.push_back({&pair, type, a, b, a && a->IsActive(), b && b->IsActive()});
    };
    for (CollisionPair& pair : previousPairs)
        if (!pair.Swept && !FindPair(m_Pairs, pair)) queuePair(pair, CollisionEventType::Exit);
    for (CollisionPair& pair : m_Pairs)
    {
        if (const CollisionPair* previous = pair.Swept ? nullptr : FindPair(previousPairs, pair))
        {
            const bool sameOrder = previous->ObjectA == pair.ObjectA && previous->ColliderA == pair.ColliderA;
            pair.NotifiedA = sameOrder ? previous->NotifiedA : previous->NotifiedB;
            pair.NotifiedB = sameOrder ? previous->NotifiedB : previous->NotifiedA;
        }
        queuePair(pair, CollisionEventType::Enter);
    }

    // 各物件は全接触から防御や命中対象を選ぶ。全員の判定が終わるまで効果を実行しない。
    for (const std::shared_ptr<ObjectBase>& object : objects)
    {
        std::vector<CollisionEvent> events;
        std::vector<std::size_t> indices;
        for (std::size_t index = 0; index < pending.size(); ++index)
        {
            const PendingPair& entry = pending[index];
            if (entry.Type == CollisionEventType::Exit) continue;
            const bool first = entry.ObjectA == object.get();
            if (!(first ? entry.NotifyA : (entry.ObjectB == object.get() && entry.NotifyB))) continue;
            const CollisionPair& pair = *entry.Pair;
            const bool notified = first ? pair.NotifiedA : pair.NotifiedB;
            events.push_back({first ? entry.ObjectB : entry.ObjectA, first ? pair.ObjectB : pair.ObjectA,
                first ? pair.ColliderA : pair.ColliderB, first ? pair.ColliderB : pair.ColliderA,
                first ? pair.ShapeA : pair.ShapeB, first ? pair.ShapeB : pair.ShapeA,
                notified ? CollisionEventType::Stay : CollisionEventType::Enter, pair.HitT});
            indices.push_back(index);
        }
        if (events.empty()) continue;
        std::vector<CollisionResponse> responses(events.size());
        object->ResolveCollisions(events, responses);
        for (std::size_t index = 0; index < indices.size(); ++index)
        {
            PendingPair& entry = pending[indices[index]];
            CollisionResponse& response = (entry.ObjectA == object.get()) ? entry.ResponseA : entry.ResponseB;
            response = responses[index];
        }
    }

    // 採用された Hurt のうち最も手前の一つにだけ当てる。その奥の Sensor には届かない。
    for (const SweptAttack& sweep : sweeps)
    {
        PendingPair* firstHit = nullptr;
        for (PendingPair& entry : pending)
        {
            const CollisionPair& pair = *entry.Pair;
            if (!pair.Swept || pair.ColliderA != sweep.Id || pair.Trigger ||
                !entry.ResponseA.Accepted || !entry.ResponseB.Accepted) continue;
            if (!firstHit || pair.HitT < firstHit->Pair->HitT ||
                (pair.HitT == firstHit->Pair->HitT && pair.ObjectB < firstHit->Pair->ObjectB)) firstHit = &entry;
        }
        if (!firstHit) continue;
        for (PendingPair& entry : pending)
        {
            const CollisionPair& pair = *entry.Pair;
            if (!pair.Swept || pair.ColliderA != sweep.Id) continue;
            if ((!pair.Trigger && &entry != firstHit) || (pair.Trigger && pair.HitT > firstHit->Pair->HitT))
                entry.ResponseA.Accepted = false;
        }
    }
    // 古い接触の Exit を先に送り、採用した接触は優先度順。同順位は従来の順序を保つ。
    std::stable_sort(pending.begin(), pending.end(), [](const PendingPair& a, const PendingPair& b)
    {
        if (a.Type != b.Type) return a.Type == CollisionEventType::Exit;
        return std::max(a.ResponseA.Priority, a.ResponseB.Priority) > std::max(b.ResponseA.Priority, b.ResponseB.Priority);
    });
    for (PendingPair& entry : pending)
    {
        if (entry.Type != CollisionEventType::Exit && (!entry.ResponseA.Accepted || !entry.ResponseB.Accepted)) continue;
        if (entry.NotifyA && entry.ObjectA) Notify(*entry.Pair, entry.Type, *entry.ObjectA, entry.ObjectB, true);
        if (entry.NotifyB && entry.ObjectB) Notify(*entry.Pair, entry.Type, *entry.ObjectB, entry.ObjectA, false);
        const CollisionPair& pair = *entry.Pair;
        if (pair.Swept && entry.ObjectB)
        {
            const auto sweep = std::find_if(sweeps.begin(), sweeps.end(),
                [&](const SweptAttack& value) { return value.Id == pair.ColliderA; });
            if (sweep != sweeps.end() && sweep->OnHit)
                sweep->OnHit({entry.ObjectB, pair.ObjectB, pair.ColliderA, pair.ColliderB,
                    pair.ShapeA, pair.ShapeB, CollisionEventType::Enter, pair.HitT});
        }
    }
    for (const SweptAttack& sweep : sweeps)
        if (sweep.OnComplete) sweep.OnComplete();
}

std::vector<ObjectBase*> CollisionSystem::Overlap(
    const Collider& collider,
    const ObjectBase* ignored,
    bool includeTriggers) const
{
    std::vector<ObjectBase*> result;
    if (!collider.Enabled) return result;
    for (const CollisionSystem::Entry& entry : CollectColliders())
    {
        ObjectBase* owner = m_Objects.FindObject(entry.Object);
        if (owner != ignored && (includeTriggers || !entry.Shape.IsTrigger()) &&
            CheckCollision(collider, entry.Shape) &&
            std::find(result.begin(), result.end(), owner) == result.end())
            result.push_back(owner);
    }
    return result;
}

StageCollisionData CollisionSystem::CollectStageCollision() const
{
    StageCollisionData data;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive()) continue;
        for (const Collider& collider : object->GetColliders())
        {
            if (!collider.Enabled || collider.IsTrigger() || collider.kind != ColliderKind::Stage) continue;
            switch (collider.type)
            {
            case ColliderType::Quad: data.WalkableSurfaces.push_back(collider.quad); break;
            case ColliderType::OBB:
            case ColliderType::Cylinder: data.Platforms.push_back(collider); break;
            case ColliderType::AABB:
            {
                Collider platform;
                platform.type = ColliderType::OBB;
                const Vector3 size = collider.aabb.Max - collider.aabb.Min;
                platform.obb = SetOBB(
                    Vector3::Zero,
                    (collider.aabb.Min + collider.aabb.Max) * 0.5f,
                    size.x,
                    size.y,
                    size.z);
                data.Platforms.push_back(std::move(platform));
                break;
            }
            case ColliderType::Ramp: data.Ramps.push_back(collider.ramp); break;
            default: break;
            }
        }
    }
    return data;
}

bool CollisionSystem::RaycastStage(const Segment& segment, float& outHitT) const
{
    bool found = false;
    outHitT = 1.0f;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive()) continue;
        for (const Collider& collider : object->GetColliders())
        {
            if (!collider.Enabled || collider.IsTrigger() || collider.kind != ColliderKind::Stage) continue;
            float hitT = 1.0f;
            bool hit = false;
            switch (collider.type)
            {
            case ColliderType::Quad:
                hit = CollisionSegmentQuad(segment, collider.quad.Corners.data(), &hitT); break;
            case ColliderType::OBB: hit = CollisionSegmentOBB(segment, collider.obb, &hitT); break;
            case ColliderType::AABB: hit = CollisionSegmentAABB(segment, collider.aabb, &hitT); break;
            case ColliderType::Cylinder: hit = CollisionSegmentCylinder(segment, collider.cylinder, &hitT); break;
            case ColliderType::Ramp: hit = CollisionSegmentRamp(segment, collider.ramp, &hitT); break;
            default: break;
            }
            if (hit && hitT < outHitT)
            {
                outHitT = hitT;
                found = true;
            }
        }
    }
    return found;
}
