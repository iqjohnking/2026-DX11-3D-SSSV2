#include "Collision/CollisionSystem.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Collision/CharacterBodyPush.h"
#include "Collision/EnvironmentSurfaceQuery.h"
#include "Collision/HeightfieldCollider.h"
#include "Object/Character/CharacterBase.h"
#include "Object/ObjectManager.h"

namespace
{
    // 移動が読む形状だけを比べる。写すたびに変わる Collider ID は見ない。
    bool IsSameTerrain(const Collider& a, const Collider& b)
    {
        if (a.shape != b.shape) return false;

        switch (a.shape)
        {
        case ColliderShape::Quad: return a.quad == b.quad;
        case ColliderShape::OBB: return a.obb == b.obb;
        case ColliderShape::Cylinder: return a.cylinder == b.cylinder;
        case ColliderShape::Ramp: return a.ramp == b.ramp;
        case ColliderShape::Heightfield: return a.heightfield == b.heightfield;
        default: return false;
        }
    }

    // 射線の粗い絞り込みに使う外枠。精密な判定の許容差で当たる分を落とさないよう、少し広げる。
    // 高度場は高さの範囲を持たないため、無限大の外枠にして必ず精密に調べる。
    BoundingBoxAABB GetRaycastBounds(const Collider& collider)
    {
        constexpr float kMargin = 0.01f;
        constexpr float kInfinity = std::numeric_limits<float>::infinity();
        BoundingBoxAABB bounds{Vector3(kInfinity, kInfinity, kInfinity), Vector3(-kInfinity, -kInfinity, -kInfinity)};
        const auto include = [&bounds](const Vector3& point)
        {
            bounds.Min = Vector3::Min(bounds.Min, point);
            bounds.Max = Vector3::Max(bounds.Max, point);
        };
        switch (collider.shape)
        {
        case ColliderShape::Quad:
            for (const Vector3& corner : collider.quad.Corners) include(corner);
            break;
        case ColliderShape::Ramp:
            for (const Vector3& vertex : collider.ramp.Vertices) include(vertex);
            break;
        case ColliderShape::OBB:
        {
            const BoundingBoxOBB& box = collider.obb;
            const Vector3 x = box.AxisX * (box.LengthX * 0.5f);
            const Vector3 y = box.AxisY * (box.LengthY * 0.5f);
            const Vector3 z = box.AxisZ * (box.LengthZ * 0.5f);
            const Vector3 extent(std::abs(x.x) + std::abs(y.x) + std::abs(z.x),
                std::abs(x.y) + std::abs(y.y) + std::abs(z.y), std::abs(x.z) + std::abs(y.z) + std::abs(z.z));
            include(box.WorldCenter - extent);
            include(box.WorldCenter + extent);
            break;
        }
        case ColliderShape::Cylinder:
        {
            const BoundingCylinder& cylinder = collider.cylinder;
            const Vector3 extent(cylinder.Radius, cylinder.Height * 0.5f, cylinder.Radius);
            include(cylinder.Center - extent);
            include(cylinder.Center + extent);
            break;
        }
        default: return {Vector3(-kInfinity, -kInfinity, -kInfinity), Vector3(kInfinity, kInfinity, kInfinity)};
        }
        const Vector3 margin(kMargin, kMargin, kMargin);
        return {bounds.Min - margin, bounds.Max + margin};
    }

    bool IsContactNeeded(const Collider& a, const Collider& b)
    {
        if (a.IsTrigger() || b.IsTrigger()) return true;

        if (a.type == ColliderType::Body && b.type == ColliderType::Body) return true;

        return (a.type == ColliderType::Hitbox && b.type == ColliderType::Hurtbox) ||
               (b.type == ColliderType::Hitbox && a.type == ColliderType::Hurtbox);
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
}

// 通知前に確定する一組の接触。効果は全オブジェクトの判定が終わってから実行する。
struct CollisionSystem::PendingPair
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

// ===== 準備 =====

std::shared_ptr<CollisionSystem> CollisionSystem::GetInstance()
{
    static const std::shared_ptr<CollisionSystem> instance = std::shared_ptr<CollisionSystem>(
        new CollisionSystem(*ObjectManager::GetInstance()));
    return instance;
}

// ===== 毎フレーム =====

void CollisionSystem::BeginFrame()
{
    if (m_IsUpdating) return;

    m_IsStageCached = false;
    EnsureStageCache();
    m_IsStageCached = true;
    // 高度の問い合わせは粒子ごとに来るので、ここで一度だけ写す。格子は共有なので軽い。
    m_Heightfields.clear();
    for (const Collider& collider : m_StageData.Terrain)
    {
        if (collider.shape == ColliderShape::Heightfield) m_Heightfields.push_back(collider.heightfield);
    }
    m_BodyStartPositions.clear();
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (const CharacterBase* character = dynamic_cast<const CharacterBase*>(object.get()); character && character->IsAlive())
        {
            m_BodyStartPositions.emplace(character->GetId(), character->GetWorldPosition());
        }
    }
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
    const std::vector<CollisionSystem::Entry> entries = CollectColliders(false);

    // 順序に意味がある。pending は previousPairs と m_Pairs の要素を、通知先は objects が保つオブジェクトを指す。
    // pendingBySweep は並べ替え前の添字なので、KeepNearestSweptHits は NotifyPending より先に呼ぶ。
    std::unordered_set<ColliderId> physicalBodies;
    std::vector<CharacterBodyPush::Body> bodies = CollectBodies(entries, physicalBodies);
    AddOverlapPairs(entries, sweeps, physicalBodies);
    AddSweptPairs(entries, sweeps);
    // この処理中だけ寿命を保持する。接触履歴には所有権を残さない。
    const std::span<const std::shared_ptr<ObjectBase>> currentObjects = m_Objects.GetObjects();
    const std::vector<std::shared_ptr<ObjectBase>> objects(currentObjects.begin(), currentObjects.end());
    // 弾ごとの接触の添字。命中の選択で、その弾の分だけを見るために使う。
    // pending は並べ替えるまで添字が変わらないため、並べ替えの前にだけ使う。
    std::unordered_map<ColliderId, std::vector<std::size_t>> pendingBySweep;
    std::vector<PendingPair> pending = BuildPendingPairs(previousPairs, pendingBySweep);
    ResolveResponses(objects, pending);
    KeepNearestSweptHits(pending, pendingBySweep);
    NotifyPending(pending, sweeps);
    CompleteSweeps(sweeps);
    if (bodies.size() > 1)
    {
        CharacterBodyPush::Resolve(bodies, CollectStageCollision());
    }
}

// ===== 細部 =====

void CollisionSystem::Clear()
{
    m_Pairs.clear();
    m_SweptAttacks.clear();
    m_BodyStartPositions.clear();
    m_Heightfields.clear();
    m_IsStageCached = false;
}

void CollisionSystem::SubmitSweptAttack(SweptAttack attack)
{
    // Update 中の追加は次のフレームへ回す。射手は Update より前に提出する。
    m_SweptAttacks.push_back(std::move(attack));
}

std::vector<CollisionSystem::Entry> CollisionSystem::CollectColliders(bool isStageIncluded) const
{
    std::vector<Entry> entries;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive())
        {
            continue;
        }
        object->SynchronizeInheritedTransform();
        for (const Collider& collider : object->GetColliders())
        {
            if (!collider.IsEnabled || collider.shape == ColliderShape::None) continue;
            if (!isStageIncluded && collider.type == ColliderType::Stage && !collider.IsTrigger()) continue;

            entries.push_back({object->GetId(), collider.GetId(), collider, object.get()});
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

std::vector<ObjectBase*> CollisionSystem::Overlap(
    const Collider& collider,
    const ObjectBase* ignored,
    bool isTriggerIncluded) const
{
    std::vector<ObjectBase*> result;
    if (!collider.IsEnabled) return result;

    for (const CollisionSystem::Entry& entry : CollectColliders(true))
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
    m_CachedStageTransformRevision = ObjectBase::GetStageTransformRevision();
    // 容量を残し、毎回の確保を避ける。
    m_OtherStageColliders.clear();
    m_PreviousTerrain.swap(m_StageData.Terrain);
    m_StageData.Terrain.clear();
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        if (!object->IsActive())
        {
            continue;
        }
        for (const Collider& collider : object->GetColliders())
        {
            if (!collider.IsEnabled || collider.IsTrigger() || collider.type != ColliderType::Stage)
            {
                continue;
            }
            switch (collider.shape)
            {
            case ColliderShape::Quad:
            case ColliderShape::OBB:
            case ColliderShape::Cylinder:
            case ColliderShape::Ramp:
            case ColliderShape::Heightfield: m_StageData.Terrain.push_back(collider); break;
            default: m_OtherStageColliders.push_back(collider); break;
            }
        }
    }
    // 変更を通知してもらわず、内容を比べて版を進める。通知の漏れで古い地形が残ることを防ぐ。
    if (std::ranges::equal(m_PreviousTerrain, m_StageData.Terrain, IsSameTerrain)) return;

    ++m_StageData.Revision;
    m_TerrainBounds.clear();
    for (const Collider& collider : m_StageData.Terrain)
    {
        m_TerrainBounds.push_back(GetRaycastBounds(collider));
    }
#ifdef _DEBUG
    EnvironmentSurfaceQuery::DebugVerifyCastDown(m_StageData);
#endif
}

void CollisionSystem::EnsureStageCache() const
{
    if (!m_IsStageCached || m_CachedStageTransformRevision != ObjectBase::GetStageTransformRevision())
    {
        for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
        {
            if (object->IsActive() && object->HasStageColliders())
            {
                object->SynchronizeInheritedTransform();
            }
        }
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
    const auto test = [&](const Collider& collider)
    {
        float hitT = 1.0f;
        if (IntersectSegment(segment, collider, hitT) && hitT < outHitT)
        {
            outHitT = hitT;
            isFound = true;
        }
    };
    for (std::size_t index = 0; index < m_StageData.Terrain.size(); ++index)
    {
        // 外枠に触れない地形は、精密な判定をしない。
        if (CollisionSegmentAABB(segment, m_TerrainBounds[index]))
        {
            test(m_StageData.Terrain[index]);
        }
    }
    for (const Collider& collider : m_OtherStageColliders)
    {
        test(collider);
    }
    return isFound;
}

std::optional<float> CollisionSystem::FindTerrainHeight(float x, float z, Vector3& outNormal) const
{
    // shortcut: 高度場の地形だけを見る。平面・足場の上でも追従させたくなったら EnvironmentSurfaceQuery へ広げる。
    std::optional<float> highest;
    for (const HeightfieldCollider& field : m_Heightfields)
    {
        float height = 0.0f;
        DirectX::SimpleMath::Vector3 normal;
        if (FindHeightfieldSurface(field, DirectX::SimpleMath::Vector3(x, 0.0f, z), height, normal) && (!highest || height > *highest))
        {
            highest = height;
            outNormal = normal;
        }
    }
    return highest;
}

// ----- Update の手順（呼び出し順） -----

std::vector<CharacterBodyPush::Body> CollisionSystem::CollectBodies(const std::vector<Entry>& entries, std::unordered_set<ColliderId>& outPhysicalBodies)
{
    std::vector<CharacterBodyPush::Body> bodies;
    for (const Entry& entry : entries)
    {
        if (entry.Shape.type != ColliderType::Body || entry.Shape.IsTrigger())
        {
            continue;
        }
        CharacterBase* character = dynamic_cast<CharacterBase*>(entry.Owner);
        if (!character || !character->IsAlive())
        {
            continue;
        }
        Vector3 startPositionDelta = Vector3::Zero;
        if (const std::unordered_map<std::uint64_t, Vector3>::iterator start = m_BodyStartPositions.find(entry.Object); start != m_BodyStartPositions.end())
        {
            startPositionDelta = start->second - character->GetWorldPosition();
        }
        const std::optional<CharacterBodyPush::Body> body = CharacterBodyPush::MakeBody(*character, entry.Id, entry.Shape, startPositionDelta);
        if (!body)
        {
            continue;
        }
        bodies.push_back(*body);
        outPhysicalBodies.insert(entry.Id);
    }
    m_BodyStartPositions.clear();
    return bodies;
}

void CollisionSystem::AddOverlapPairs(const std::vector<Entry>& entries, const std::vector<SweptAttack>& sweeps,
    const std::unordered_set<ColliderId>& physicalBodies)
{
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
}

void CollisionSystem::AddSweptPairs(const std::vector<Entry>& entries, const std::vector<SweptAttack>& sweeps)
{
    // 弾が当たり得るのは Hurt と Sensor だけ。全ての弾で同じ候補を使う。
    std::vector<const Entry*> sweepTargets;
    for (const Entry& entry : entries)
    {
        if (entry.Shape.type == ColliderType::Hurtbox || entry.Shape.type == ColliderType::Sensor)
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
            switch (target.Shape.shape)
            {
            case ColliderShape::Sphere:
            {
                CollisionBoundingSphere bounds = target.Shape.sphere;
                bounds.Radius += sweep.Radius;
                isHit = CollisionSegmentSphere(sweep.Path, bounds, &hitT);
                break;
            }
            case ColliderShape::Capsule:
            {
                BoundingCapsule bounds = target.Shape.capsule;
                bounds.Radius += sweep.Radius;
                isHit = CollisionSegmentCapsule(sweep.Path, bounds, &hitT);
                break;
            }
            case ColliderShape::Cylinder:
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
            attack.shape = ColliderShape::Sphere;
            attack.type = ColliderType::Hitbox;
            attack.Attack = sweep.Attack;
            attack.sphere = {Vector3::Lerp(sweep.Path.StartPoint, sweep.Path.EndPoint, hitT), sweep.Radius};
            m_Pairs.push_back({sweep.OwnerObjectId, target.Object, sweep.Id, target.Id, attack, target.Shape,
                target.Shape.IsTrigger(), false, false, true, hitT});
        }
    }
}

std::vector<CollisionSystem::PendingPair> CollisionSystem::BuildPendingPairs(std::vector<CollisionPair>& previousPairs,
    std::unordered_map<ColliderId, std::vector<std::size_t>>& outPendingBySweep)
{
    std::vector<PendingPair> pending;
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
            outPendingBySweep[pair.ColliderA].push_back(pending.size());
        }
        pending.push_back(MakePendingPair(m_Objects, pair, CollisionEventType::Enter));
    }
    return pending;
}

void CollisionSystem::ResolveResponses(const std::vector<std::shared_ptr<ObjectBase>>& objects, std::vector<PendingPair>& pending)
{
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
}

void CollisionSystem::KeepNearestSweptHits(std::vector<PendingPair>& pending,
    const std::unordered_map<ColliderId, std::vector<std::size_t>>& pendingBySweep)
{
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
}

void CollisionSystem::NotifyPending(std::vector<PendingPair>& pending, const std::vector<SweptAttack>& sweeps)
{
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
}

void CollisionSystem::CompleteSweeps(const std::vector<SweptAttack>& sweeps)
{
    for (const SweptAttack& sweep : sweeps)
    {
        if (sweep.OnComplete)
        {
            sweep.OnComplete();
        }
    }
}

CollisionSystem::PendingPair CollisionSystem::MakePendingPair(const ObjectManager& objects, CollisionPair& pair, CollisionEventType type)
{
    ObjectBase* a = objects.FindObject(pair.ObjectA);
    ObjectBase* b = objects.FindObject(pair.ObjectB);
    // 通知対象も回呼前に確定する。Exit の相手は既に削除されている場合がある。
    return {&pair, type, a, b, a && a->IsActive(), b && b->IsActive()};
}
