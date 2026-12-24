#include "Object/Character/CharacterBodyPush.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

#include "Collision/CollisionSystem.h"
#include "Object/Character/CharacterBase.h"
#include "Object/ObjectManager.h"

namespace
{
    // 一フレームの押し戻し候補。Character は解算中だけ借用する。
    struct Body
    {
        CharacterBase* Character;
        Vector3 Center;
        Vector3 Start;
        float Radius;
        float Bottom;
        float Top;
        CharacterWeight Weight;
        Vector3 Offset{};
        Vector3 Correction{};
        float MaxCorrection = 0.0f;
    };

    bool GetBodyBounds(const Collider& shape, Vector3& center, float& radius, float& bottom, float& top)
    {
        center = shape.GetCenter();
        switch (shape.shape)
        {
        case ColliderShape::Capsule:
            radius = shape.capsule.Radius;
            bottom = std::min(shape.capsule.StartPoint.y, shape.capsule.EndPoint.y) - radius;
            top = std::max(shape.capsule.StartPoint.y, shape.capsule.EndPoint.y) + radius;
            break;
        case ColliderShape::Cylinder:
            radius = shape.cylinder.Radius;
            bottom = center.y - shape.cylinder.Height * 0.5f;
            top = center.y + shape.cylinder.Height * 0.5f;
            break;
        case ColliderShape::Sphere:
            radius = shape.sphere.Radius;
            bottom = center.y - radius;
            top = center.y + radius;
            break;
        default: return false;
        }
        return radius > 0.0f && top > bottom;
    }

    // 移動の開始位置と押し戻し後の位置を含む、X 軸上の範囲。
    float BodyMinX(const Body& body)
    {
        return std::min(body.Start.x, body.Center.x + body.Offset.x) - body.Radius;
    }

    float BodyMaxX(const Body& body)
    {
        return std::max(body.Start.x, body.Center.x + body.Offset.x) + body.Radius;
    }

    void AccumulateCorrection(Body& body, const Vector3& correction)
    {
        body.Correction += correction;
        body.MaxCorrection = std::max(body.MaxCorrection, correction.Length());
    }

    // 押し戻しに使える形（Capsule・Cylinder・Sphere で大きさがある）なら候補を作る。
    // startPositionDelta はフレーム開始時の位置から今の位置を引いたもの。形の中心を移動前へ戻して Start にする。
    std::optional<Body> MakeBody(CharacterBase& character, const Collider& shape, const Vector3& startPositionDelta)
    {
        Body body{};
        body.Character = &character;
        if (!GetBodyBounds(shape, body.Center, body.Radius, body.Bottom, body.Top))
        {
            return std::nullopt;
        }
        body.Start = body.Center + startPositionDelta;
        body.Weight = character.GetMovement().GetSettings().Weight;
        return body;
    }

    std::vector<Body> CollectBodies(const ObjectManager& objects,
        const std::unordered_map<std::uint64_t, Vector3>& startPositions)
    {
        std::vector<Body> bodies;
        for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
        {
            CharacterBase* character = dynamic_cast<CharacterBase*>(object.get());
            if (!character || !character->IsAlive()) continue;

            Vector3 startPositionDelta = Vector3::Zero;
            if (const auto start = startPositions.find(character->GetId()); start != startPositions.end())
            {
                startPositionDelta = start->second - character->GetWorldPosition();
            }
            for (const Collider& collider : character->GetColliders())
            {
                if (!collider.IsEnabled || collider.IsTrigger() || collider.type != ColliderType::Body) continue;

                if (const std::optional<Body> body = MakeBody(*character, collider, startPositionDelta))
                {
                    bodies.push_back(*body);
                }
            }
        }
        return bodies;
    }

    void SolveOverlaps(std::span<Body> bodies, const StageCollisionData& stage)
    {
        // Body だけを X 軸で絞る。反復ごとに候補を更新し、押された先の隣人も扱う。
        std::vector<std::size_t> order(bodies.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        constexpr int kMaxBodyIterations = 8; // 密集時の計算量を制限する解算上限。
        for (int iteration = 0; iteration < kMaxBodyIterations; ++iteration)
        {
            for (Body& body : bodies) { body.Correction = Vector3::Zero; body.MaxCorrection = 0.0f; }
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
                Body& a = bodies[order[first]];
                for (std::size_t second = first + 1; second < order.size(); ++second)
                {
                    Body& b = bodies[order[second]];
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
                    float shareA = 0.5f;
                    if (a.Weight != b.Weight)
                    {
                        shareA = (a.Weight < b.Weight) ? 1.0f : 0.0f;
                    }
                    AccumulateCorrection(a, -normal * (penetration * shareA));
                    AccumulateCorrection(b, normal * (penetration * (1.0f - shareA)));
                }
            }
            bool isMoved = false;
            for (std::size_t index : order)
            {
                Body& body = bodies[index];
                const float length = body.Correction.Length();
                if (length <= 1.0e-6f)
                {
                    continue;
                }
                // 多数の接触の和で飛ばないよう、最大の一接触分までに抑える。
                body.Correction *= std::min(1.0f, body.MaxCorrection / length);
                Transform transform = body.Character->GetWorldTransform();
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
}

// ===== 毎フレーム =====

void CharacterBodyPush::BeginFrame(const ObjectManager& objects)
{
    m_StartPositions.clear();
    for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
    {
        if (const CharacterBase* character = dynamic_cast<const CharacterBase*>(object.get()); character && character->IsAlive())
        {
            m_StartPositions.emplace(character->GetId(), character->GetWorldPosition());
        }
    }
}

void CharacterBodyPush::Resolve(const ObjectManager& objects, const CollisionSystem& collision)
{
    std::vector<Body> bodies = CollectBodies(objects, m_StartPositions);
    m_StartPositions.clear();
    if (bodies.size() > 1)
    {
        SolveOverlaps(bodies, collision.CollectStageCollision());
    }
}
