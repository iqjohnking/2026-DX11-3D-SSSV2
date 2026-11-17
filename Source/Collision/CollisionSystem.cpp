#include "Collision/CollisionSystem.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <span>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Camera/CameraInteractionState.h"
#include "Object/Character/CharacterBase.h"
#include "Object/ObjectManager.h"

namespace
{
    bool IntersectStageSegment(const Segment& segment, const Collider& collider, float& hitT)
    {
        switch (collider.type)
        {
        case ColliderType::Quad: return CollisionSegmentQuad(segment, collider.quad.Corners.data(), &hitT);
        case ColliderType::OBB: return CollisionSegmentOBB(segment, collider.obb, &hitT);
        case ColliderType::AABB: return CollisionSegmentAABB(segment, collider.aabb, &hitT);
        case ColliderType::Cylinder: return CollisionSegmentCylinder(segment, collider.cylinder, &hitT);
        case ColliderType::Ramp: return CollisionSegmentRamp(segment, collider.ramp, &hitT);
        default: return false;
        }
    }

    bool IntersectCameraSegment(const Segment& segment, const Collider& collider, float& hitT)
    {
        if (collider.type == ColliderType::Sphere) return CollisionSegmentSphere(segment, collider.sphere, &hitT);
        if (collider.type == ColliderType::Capsule) return CollisionSegmentCapsule(segment, collider.capsule, &hitT);
        return IntersectStageSegment(segment, collider, hitT);
    }

    bool IsCameraCollider(const Collider& collider)
    {
        if (!collider.IsEnabled || collider.IsTrigger()) return false;
        return collider.kind == ColliderKind::Stage || collider.kind == ColliderKind::Body || collider.IsCameraShape;
    }

    bool IsContactNeeded(const Collider& a, const Collider& b)
    {
        if (a.IsTrigger() || b.IsTrigger()) return true;

        if (a.kind == ColliderKind::Body && b.kind == ColliderKind::Body) return true;

        return (a.kind == ColliderKind::Attack && b.kind == ColliderKind::Hurt) ||
               (b.kind == ColliderKind::Attack && a.kind == ColliderKind::Hurt);
    }

    struct BodyPush
    {
        CharacterBase* Character;
        ColliderId Id;
        Vector3 Center;
        Vector3 Start;
        float Radius;
        float Bottom;
        float Top;
        float Weight;
        Vector3 Offset{};
        Vector3 Correction{};
        float MaxCorrection = 0.0f;
    };

    bool GetBodyBounds(const Collider& shape, Vector3& center, float& radius, float& bottom, float& top)
    {
        center = shape.GetCenter();
        switch (shape.type)
        {
        case ColliderType::Capsule:
            radius = shape.capsule.Radius;
            bottom = std::min(shape.capsule.StartPoint.y, shape.capsule.EndPoint.y) - radius;
            top = std::max(shape.capsule.StartPoint.y, shape.capsule.EndPoint.y) + radius;
            break;
        case ColliderType::Cylinder:
            radius = shape.cylinder.Radius;
            bottom = center.y - shape.cylinder.Height * 0.5f;
            top = center.y + shape.cylinder.Height * 0.5f;
            break;
        case ColliderType::Sphere:
            radius = shape.sphere.Radius;
            bottom = center.y - radius;
            top = center.y + radius;
            break;
        default: return false;
        }
        return radius > 0.0f && top > bottom;
    }

    // 移動の開始位置と押し戻し後の位置を含む、X 軸上の範囲。
    float BodyMinX(const BodyPush& body)
    {
        return std::min(body.Start.x, body.Center.x + body.Offset.x) - body.Radius;
    }

    float BodyMaxX(const BodyPush& body)
    {
        return std::max(body.Start.x, body.Center.x + body.Offset.x) + body.Radius;
    }

    void AccumulateCorrection(BodyPush& body, const Vector3& correction)
    {
        body.Correction += correction;
        body.MaxCorrection = std::max(body.MaxCorrection, correction.Length());
    }

    void ResolveBodyPushes(std::vector<BodyPush>& bodies, const StageCollisionData& stage)
    {
        // Body だけを X 軸で絞る。反復ごとに候補を更新し、押された先の隣人も扱う。
        std::vector<std::size_t> order;
        order.reserve(bodies.size());
        for (std::size_t index = 0; index < bodies.size(); ++index)
        {
            const BodyPush& body = bodies[index];
            const Collider* collider = body.Character->FindCollider(body.Id);
            if (body.Character->IsAlive() && collider && collider->IsEnabled)
            {
                order.push_back(index);
            }
        }
        constexpr int kMaxBodyIterations = 8; // 密集時の計算量を制限する解算上限。
        for (int iteration = 0; iteration < kMaxBodyIterations; ++iteration)
        {
            for (BodyPush& body : bodies) { body.Correction = Vector3::Zero; body.MaxCorrection = 0.0f; }
            std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b)
            {
                const float left = BodyMinX(bodies[a]);
                const float right = BodyMinX(bodies[b]);
                if (left != right)
                {
                    return left < right;
                }
                return bodies[a].Character->GetId() < bodies[b].Character->GetId();
            });
            for (std::size_t first = 0; first < order.size(); ++first)
            {
                BodyPush& a = bodies[order[first]];
                for (std::size_t second = first + 1; second < order.size(); ++second)
                {
                    BodyPush& b = bodies[order[second]];
                    if (BodyMinX(b) > BodyMaxX(a))
                    {
                        break;
                    }
                    if (a.Character == b.Character || a.Top + a.Offset.y <= b.Bottom + b.Offset.y ||
                        b.Top + b.Offset.y <= a.Bottom + a.Offset.y)
                    {
                        continue;
                    }
                    const float radius = a.Radius + b.Radius;
                    Vector3 start = b.Start - a.Start;
                    Vector3 delta = b.Center + b.Offset - a.Center - a.Offset;
                    start.y = delta.y = 0.0f;
                    Vector3 normal = delta;
                    float hitT = 1.0f;
                    bool isSwept = false;
                    // 最終位置が入れ替わる移動も、最初に接触した側で止める。
                    if (start.LengthSquared() >= radius * radius && (delta - start).LengthSquared() > 1.0e-12f)
                    {
                        isSwept = CollisionSegmentSphere({start, delta}, {Vector3::Zero, radius}, &hitT);
                        if (isSwept)
                        {
                            normal = Vector3::Lerp(start, delta, hitT);
                        }
                    }
                    if (!isSwept && delta.LengthSquared() >= radius * radius)
                    {
                        continue;
                    }
                    if (normal.LengthSquared() <= 1.0e-12f)
                    {
                        normal = start;
                    }
                    if (normal.LengthSquared() <= 1.0e-12f)
                    {
                        normal = (a.Character->GetId() < b.Character->GetId()) ? Vector3::UnitX : -Vector3::UnitX;
                    }
                    normal.Normalize();
                    const float penetration = radius - delta.Dot(normal);
                    if (penetration <= 1.0e-5f)
                    {
                        continue;
                    }
                    if (a.Weight == 0.0f && b.Weight == 0.0f)
                    {
                        // 押すのではなく、自分が接触後に進んだ分を取り消す。
                        Vector3 moveA = a.Center + a.Offset - a.Start;
                        Vector3 moveB = b.Center + b.Offset - b.Start;
                        moveA.y = moveB.y = 0.0f;
                        if (isSwept)
                        {
                            AccumulateCorrection(a, moveA * (hitT - 1.0f));
                            AccumulateCorrection(b, moveB * (hitT - 1.0f));
                        }
                        else
                        {
                            AccumulateCorrection(a, -normal * std::min(penetration, std::max(0.0f, moveA.Dot(normal))));
                            AccumulateCorrection(b, normal * std::min(penetration, std::max(0.0f, -moveB.Dot(normal))));
                        }
                        continue;
                    }
                    // 最大値で割ってから比率化し、大きな設定値でも加算を溢れさせない。
                    const float scale = std::max(a.Weight, b.Weight);
                    const float weightA = a.Weight / scale;
                    const float weightB = b.Weight / scale;
                    AccumulateCorrection(a, -normal * (penetration * weightA / (weightA + weightB)));
                    AccumulateCorrection(b, normal * (penetration * weightB / (weightA + weightB)));
                }
            }
            bool isMoved = false;
            for (std::size_t index : order)
            {
                BodyPush& body = bodies[index];
                const float length = body.Correction.Length();
                if (length <= 1.0e-6f)
                {
                    continue;
                }
                // 多数の接触の和で飛ばないよう、最大の一接触分までに抑える。
                body.Correction *= std::min(1.0f, body.MaxCorrection / length);
                Transform transform = body.Character->GetTransform();
                transform.SetPosition(transform.GetPosition() + body.Offset);
                const Vector3 correction = body.Character->GetMovement().ConstrainBodyPush(transform, stage, body.Correction);
                body.Offset += correction;
                isMoved = isMoved || correction.LengthSquared() > 1.0e-12f;
            }
            if (!isMoved)
            {
                break;
            }
        }
        // 解算中は実物を動かさず、装備や Collider の同期は一人一回だけ行う。
        for (std::size_t index : order)
        {
            bodies[index].Character->ApplyBodyPush(bodies[index].Offset, stage);
        }
    }

    const CollisionPair* FindPair(const std::vector<CollisionPair>& pairs, const CollisionPair& target)
    {
        for (const CollisionPair& pair : pairs)
        {
            // 収集順序が変わっても同じ組み合わせを追跡する。
            const bool isSame = pair.ObjectA == target.ObjectA && pair.ObjectB == target.ObjectB &&
                              pair.ColliderA == target.ColliderA && pair.ColliderB == target.ColliderB;
            const bool isReversed = pair.ObjectA == target.ObjectB && pair.ObjectB == target.ObjectA &&
                                  pair.ColliderA == target.ColliderB && pair.ColliderB == target.ColliderA;
            if ((isSame || isReversed) && pair.IsTrigger == target.IsTrigger)
            {
                return &pair;
            }
        }
        return nullptr;
    }

    const CollisionSystem::SweptAttack* FindSweep(const std::vector<CollisionSystem::SweptAttack>& sweeps, ColliderId id)
    {
        for (const CollisionSystem::SweptAttack& sweep : sweeps)
        {
            if (sweep.Id == id)
            {
                return &sweep;
            }
        }
        return nullptr;
    }

    // 通知前に確定する一組の接触。効果は全オブジェクトの判定が終わってから実行する。
    struct PendingPair
    {
        CollisionPair* Pair;
        CollisionEventType Type;
        ObjectBase* ObjectA;
        ObjectBase* ObjectB;
        bool IsANotificationNeeded;
        bool IsBNotificationNeeded;
        CollisionResponse ResponseA{};
        CollisionResponse ResponseB{};
    };

    PendingPair MakePendingPair(const ObjectManager& objects, CollisionPair& pair, CollisionEventType type)
    {
        ObjectBase* a = objects.FindObject(pair.ObjectA);
        ObjectBase* b = objects.FindObject(pair.ObjectB);
        // 通知対象も回呼前に確定する。Exit の相手は既に削除されている場合がある。
        return {&pair, type, a, b, a && a->IsActive(), b && b->IsActive()};
    }
}

std::shared_ptr<CollisionSystem> CollisionSystem::GetInstance()
{
    static const std::shared_ptr<CollisionSystem> instance = std::shared_ptr<CollisionSystem>(
        new CollisionSystem(*ObjectManager::GetInstance()));
    return instance;
}

void CollisionSystem::Clear()
{
    m_Pairs.clear();
    m_SweptAttacks.clear();
    m_BodyStartPositions.clear();
    m_IsStageCached = false;
}

void CollisionSystem::BeginFrame()
{
    if (m_IsUpdating) return;

    RebuildStageCache();
    m_IsStageCached = true;
    m_BodyStartPositions.clear();
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (const CharacterBase* character = dynamic_cast<const CharacterBase*>(object.get()); character && character->IsAlive())
        {
            m_BodyStartPositions.emplace(character->GetId(), character->GetTransform().GetPosition());
        }
    }
}

std::vector<CollisionSystem::Entry> CollisionSystem::CollectColliders() const
{
    std::vector<Entry> entries;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive())
        {
            continue;
        }
        for (const Collider& collider : object->GetColliders())
        {
            if (collider.IsEnabled && collider.type != ColliderType::None)
            {
                entries.push_back({object->GetId(), collider.GetId(), collider, object.get()});
            }
        }
    }
    return entries;
}

void CollisionSystem::Notify(CollisionPair& pair, CollisionEventType type, ObjectBase& receiver, ObjectBase* other, bool isFirst)
{
    bool& isNotified = isFirst ? pair.IsANotified : pair.IsBNotified;
    if (type == CollisionEventType::Exit && !isNotified) return;

    CollisionEventType sideType = CollisionEventType::Enter;
    if (type == CollisionEventType::Exit)
    {
        sideType = CollisionEventType::Exit;
    }
    else if (isNotified)
    {
        sideType = CollisionEventType::Stay;
    }
    isNotified = type != CollisionEventType::Exit;
    const CollisionEvent data{other, isFirst ? pair.ObjectB : pair.ObjectA,
        isFirst ? pair.ColliderA : pair.ColliderB, isFirst ? pair.ColliderB : pair.ColliderA,
        isFirst ? pair.ShapeA : pair.ShapeB, isFirst ? pair.ShapeB : pair.ShapeA, sideType, pair.HitT};
    // 採用済みの通知は、先の回呼による無効化・削除要求で取り消さない。
    if (pair.IsTrigger)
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
    if (m_IsUpdating) return;

    m_IsUpdating = true;
    // 終了時にフレームの地形キャッシュも閉じる。以降のフレーム外の問い合わせは集め直す。
    struct UpdateGuard
    {
        bool& IsUpdating;
        bool& IsStageCached;
        ~UpdateGuard() { IsUpdating = false; IsStageCached = false; }
    } guard{m_IsUpdating, m_IsStageCached};
    const std::vector<SweptAttack> sweeps = std::move(m_SweptAttacks);
    m_SweptAttacks.clear();
    std::vector<CollisionPair> previousPairs = std::move(m_Pairs);
    m_Pairs.clear();
    // 通知中の変更が今回の幾何判定を変えないよう、形状を写してから判定する。
    const std::vector<CollisionSystem::Entry> entries = CollectColliders();
    std::vector<BodyPush> bodies;
    std::unordered_set<ColliderId> physicalBodies;
    for (const Entry& entry : entries)
    {
        if (entry.Shape.kind != ColliderKind::Body || entry.Shape.IsTrigger())
        {
            continue;
        }
        CharacterBase* character = dynamic_cast<CharacterBase*>(entry.Owner);
        if (!character || !character->IsAlive())
        {
            continue;
        }
        BodyPush body{};
        body.Character = character;
        body.Id = entry.Id;
        if (!GetBodyBounds(entry.Shape, body.Center, body.Radius, body.Bottom, body.Top))
        {
            continue;
        }
        body.Start = body.Center;
        if (const std::unordered_map<std::uint64_t, Vector3>::iterator start = m_BodyStartPositions.find(entry.Object); start != m_BodyStartPositions.end())
        {
            body.Start += start->second - character->GetTransform().GetPosition();
        }
        body.Weight = character->GetMovement().GetSettings().BodyPushWeight;
        bodies.push_back(body);
        physicalBodies.insert(entry.Id);
    }
    m_BodyStartPositions.clear();
    // 弾の Collider は移動区間で別に判定するため、通常の組み合わせから除く。
    std::unordered_set<ColliderId> sweepIds;
    for (const SweptAttack& sweep : sweeps)
    {
        sweepIds.insert(sweep.Id);
    }
    for (std::size_t first = 0; first < entries.size(); ++first)
    {
        for (std::size_t second = first + 1; second < entries.size(); ++second)
        {
            const CollisionSystem::Entry& a = entries[first];
            const CollisionSystem::Entry& b = entries[second];
            if (a.Object == b.Object || !IsContactNeeded(a.Shape, b.Shape) || sweepIds.contains(a.Id) || sweepIds.contains(b.Id))
            {
                continue;
            }
            if (physicalBodies.contains(a.Id) && physicalBodies.contains(b.Id))
            {
                continue;
            }
            // 役割で絞った後にだけ幾何判定を行う。Body の押し戻しは専用の水平解算で扱う。
            if (!IsColliding(a.Shape, b.Shape))
            {
                continue;
            }
            m_Pairs.push_back({a.Object, b.Object, a.Id, b.Id, a.Shape, b.Shape,
                               a.Shape.IsTrigger() || b.Shape.IsTrigger()});
        }
    }
    // 弾が当たり得るのは Hurt と Sensor だけ。全ての弾で同じ候補を使う。
    std::vector<const Entry*> sweepTargets;
    for (const Entry& entry : entries)
    {
        if (entry.Shape.kind == ColliderKind::Hurt || entry.Shape.kind == ColliderKind::Sensor)
        {
            sweepTargets.push_back(&entry);
        }
    }
    // オブジェクトの最終位置が揃ってから、弾の移動区間を同じ接触一覧へ加える。
    for (const SweptAttack& sweep : sweeps)
    {
        if (sweep.OwnerObjectId != 0)
        {
            const ObjectBase* owner = m_Objects.FindObject(sweep.OwnerObjectId);
            if (!owner || !owner->IsActive())
            {
                continue;
            }
        }
        for (const Entry* candidate : sweepTargets)
        {
            const Entry& target = *candidate;
            if (target.Object == sweep.OwnerObjectId)
            {
                continue;
            }
            // 収集から通知までの間は回呼が走らないため、収集時の所有者をそのまま使える。
            if (!sweep.CanHit || !sweep.CanHit(*target.Owner, target.Shape))
            {
                continue;
            }
            float hitT = 1.0f;
            bool isHit = false;
            switch (target.Shape.type)
            {
            case ColliderType::Sphere:
            {
                CollisionBoundingSphere bounds = target.Shape.sphere;
                bounds.Radius += sweep.Radius;
                isHit = CollisionSegmentSphere(sweep.Path, bounds, &hitT);
                break;
            }
            case ColliderType::Capsule:
            {
                BoundingCapsule bounds = target.Shape.capsule;
                bounds.Radius += sweep.Radius;
                isHit = CollisionSegmentCapsule(sweep.Path, bounds, &hitT);
                break;
            }
            case ColliderType::Cylinder:
            {
                BoundingCylinder bounds = target.Shape.cylinder;
                bounds.Radius += sweep.Radius;
                bounds.Height += sweep.Radius * 2.0f;
                isHit = CollisionSegmentCylinder(sweep.Path, bounds, &hitT);
                break;
            }
            default: break;
            }
            // hitT も StageT も Path 上の割合。対象が壁と同じか奥にあれば、弾は届かない。
            if (!isHit || (sweep.IsHitStage && hitT >= sweep.StageT))
            {
                continue;
            }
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
    std::vector<PendingPair> pending;
    // 弾ごとの接触の添字。命中の選択で、その弾の分だけを見るために使う。
    // pending は並べ替えるまで添字が変わらないため、並べ替えの前にだけ使う。
    std::unordered_map<ColliderId, std::vector<std::size_t>> pendingBySweep;
    for (CollisionPair& pair : previousPairs)
    {
        if (!pair.IsSwept && !FindPair(m_Pairs, pair))
        {
            pending.push_back(MakePendingPair(m_Objects, pair, CollisionEventType::Exit));
        }
    }
    for (CollisionPair& pair : m_Pairs)
    {
        if (const CollisionPair* previous = pair.IsSwept ? nullptr : FindPair(previousPairs, pair))
        {
            const bool isSameOrder = previous->ObjectA == pair.ObjectA && previous->ColliderA == pair.ColliderA;
            pair.IsANotified = isSameOrder ? previous->IsANotified : previous->IsBNotified;
            pair.IsBNotified = isSameOrder ? previous->IsBNotified : previous->IsANotified;
        }
        if (pair.IsSwept)
        {
            pendingBySweep[pair.ColliderA].push_back(pending.size());
        }
        pending.push_back(MakePendingPair(m_Objects, pair, CollisionEventType::Enter));
    }

    // 各オブジェクトは全接触から防御や命中対象を選ぶ。全員の判定が終わるまで効果を実行しない。
    for (const std::shared_ptr<ObjectBase>& object : objects)
    {
        std::vector<CollisionEvent> events;
        std::vector<std::size_t> indices;
        for (std::size_t index = 0; index < pending.size(); ++index)
        {
            const PendingPair& entry = pending[index];
            if (entry.Type == CollisionEventType::Exit)
            {
                continue;
            }
            const bool isFirst = entry.ObjectA == object.get();
            if (!(isFirst ? entry.IsANotificationNeeded : (entry.ObjectB == object.get() && entry.IsBNotificationNeeded)))
            {
                continue;
            }
            const CollisionPair& pair = *entry.Pair;
            const bool isNotified = isFirst ? pair.IsANotified : pair.IsBNotified;
            events.push_back({isFirst ? entry.ObjectB : entry.ObjectA, isFirst ? pair.ObjectB : pair.ObjectA,
                isFirst ? pair.ColliderA : pair.ColliderB, isFirst ? pair.ColliderB : pair.ColliderA,
                isFirst ? pair.ShapeA : pair.ShapeB, isFirst ? pair.ShapeB : pair.ShapeA,
                isNotified ? CollisionEventType::Stay : CollisionEventType::Enter, pair.HitT});
            indices.push_back(index);
        }
        if (events.empty())
        {
            continue;
        }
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
    for (const auto& [sweepId, indices] : pendingBySweep)
    {
        PendingPair* firstHit = nullptr;
        for (std::size_t index : indices)
        {
            PendingPair& entry = pending[index];
            const CollisionPair& pair = *entry.Pair;
            if (pair.IsTrigger || !entry.ResponseA.IsAccepted || !entry.ResponseB.IsAccepted)
            {
                continue;
            }
            if (!firstHit || pair.HitT < firstHit->Pair->HitT ||
                (pair.HitT == firstHit->Pair->HitT && pair.ObjectB < firstHit->Pair->ObjectB))
            {
                firstHit = &entry;
            }
        }
        if (!firstHit)
        {
            continue;
        }
        for (std::size_t index : indices)
        {
            PendingPair& entry = pending[index];
            const CollisionPair& pair = *entry.Pair;
            if ((!pair.IsTrigger && &entry != firstHit) || (pair.IsTrigger && pair.HitT > firstHit->Pair->HitT))
            {
                entry.ResponseA.IsAccepted = false;
            }
        }
    }
    // 古い接触の Exit を先に送り、採用した接触は優先度順。同順位は従来の順序を保つ。
    std::stable_sort(pending.begin(), pending.end(), [](const PendingPair& a, const PendingPair& b)
    {
        if (a.Type != b.Type)
        {
            return a.Type == CollisionEventType::Exit;
        }
        return std::max(a.ResponseA.Priority, a.ResponseB.Priority) > std::max(b.ResponseA.Priority, b.ResponseB.Priority);
    });
    for (PendingPair& entry : pending)
    {
        if (entry.Type != CollisionEventType::Exit && (!entry.ResponseA.IsAccepted || !entry.ResponseB.IsAccepted))
        {
            continue;
        }
        if (entry.IsANotificationNeeded && entry.ObjectA)
        {
            Notify(*entry.Pair, entry.Type, *entry.ObjectA, entry.ObjectB, true);
        }
        if (entry.IsBNotificationNeeded && entry.ObjectB)
        {
            Notify(*entry.Pair, entry.Type, *entry.ObjectB, entry.ObjectA, false);
        }
        const CollisionPair& pair = *entry.Pair;
        if (pair.IsSwept && entry.ObjectB)
        {
            if (const SweptAttack* sweep = FindSweep(sweeps, pair.ColliderA); sweep && sweep->OnHit)
            {
                sweep->OnHit({entry.ObjectB, pair.ObjectB, pair.ColliderA, pair.ColliderB,
                    pair.ShapeA, pair.ShapeB, CollisionEventType::Enter, pair.HitT});
            }
        }
    }
    for (const SweptAttack& sweep : sweeps)
    {
        if (sweep.OnComplete)
        {
            sweep.OnComplete();
        }
    }
    if (bodies.size() > 1)
    {
        ResolveBodyPushes(bodies, CollectStageCollision());
    }
}

std::vector<ObjectBase*> CollisionSystem::Overlap(
    const Collider& collider,
    const ObjectBase* ignored,
    bool isTriggerIncluded) const
{
    std::vector<ObjectBase*> result;
    if (!collider.IsEnabled) return result;

    for (const CollisionSystem::Entry& entry : CollectColliders())
    {
        ObjectBase* owner = m_Objects.FindObject(entry.Object);
        if (owner != ignored && (isTriggerIncluded || !entry.Shape.IsTrigger()) &&
            IsColliding(collider, entry.Shape) &&
            std::find(result.begin(), result.end(), owner) == result.end())
        {
            result.push_back(owner);
        }
    }
    return result;
}

void CollisionSystem::RebuildStageCache() const
{
    // 容量を残し、毎回の確保を避ける。
    m_StageColliders.clear();
    m_StageData.WalkableSurfaces.clear();
    m_StageData.Platforms.clear();
    m_StageData.Ramps.clear();
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive())
        {
            continue;
        }
        for (const Collider& collider : object->GetColliders())
        {
            if (!collider.IsEnabled || collider.IsTrigger() || collider.kind != ColliderKind::Stage)
            {
                continue;
            }
            m_StageColliders.push_back(collider);
            switch (collider.type)
            {
            case ColliderType::Quad: m_StageData.WalkableSurfaces.push_back(collider.quad); break;
            case ColliderType::OBB:
            case ColliderType::Cylinder: m_StageData.Platforms.push_back(collider); break;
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
                m_StageData.Platforms.push_back(std::move(platform));
                break;
            }
            case ColliderType::Ramp: m_StageData.Ramps.push_back(collider.ramp); break;
            default: break;
            }
        }
    }
}

void CollisionSystem::EnsureStageCache() const
{
    if (!m_IsStageCached)
    {
        RebuildStageCache();
    }
}

const StageCollisionData& CollisionSystem::CollectStageCollision() const
{
    EnsureStageCache();
    return m_StageData;
}

bool CollisionSystem::RaycastStage(const Segment& segment, float& outHitT) const
{
    EnsureStageCache();
    bool isFound = false;
    outHitT = 1.0f;
    for (const Collider& collider : m_StageColliders)
    {
        float hitT = 1.0f;
        if (IntersectStageSegment(segment, collider, hitT) && hitT < outHitT)
        {
            outHitT = hitT;
            isFound = true;
        }
    }
    return isFound;
}

bool CollisionSystem::RaycastCameraBlock(const Segment& segment, float& outHitT, const ObjectBase* ignored) const
{
    bool isFound = false;
    outHitT = 1.0f;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive() || object.get() == ignored)
        {
            continue;
        }
        // カメラと関わらない物体は状態を持たない。持っていても避障が無効なら対象外。
        const CameraInteractionState* camera = object->GetCameraInteractionState();
        if (!camera || !camera->GetSettings().IsCollisionEnabled)
        {
            continue;
        }
        for (const Collider& collider : object->GetColliders())
        {
            if (!IsCameraCollider(collider))
            {
                continue;
            }
            float hitT = 1.0f;
            if (!IntersectCameraSegment(segment, collider, hitT))
            {
                continue;
            }
            // 敵や弾は動いて視線の起点を内側に含むことがある。その場合は遮りとして扱わず、
            // 腕が支点まで縮むのを防ぐ。地形は起点が内側に入らないため従来どおり扱う。
            if (collider.kind != ColliderKind::Stage && hitT <= 0.0f)
            {
                continue;
            }
            if (!isFound || hitT < outHitT)
            {
                outHitT = hitT;
                isFound = true;
            }
        }
    }
    return isFound;
}

bool CollisionSystem::IsCameraOccluding(const ObjectBase& object, std::span<const Segment> segments)
{
    for (const Collider& collider : object.GetColliders())
    {
        if (!IsCameraCollider(collider))
        {
            continue;
        }
        for (const Segment& segment : segments)
        {
            float hitT = 1.0f;
            if (IntersectCameraSegment(segment, collider, hitT)) return true;
        }
    }
    return false;
}
