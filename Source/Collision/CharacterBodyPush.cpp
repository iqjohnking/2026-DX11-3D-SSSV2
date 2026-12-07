#include "Collision/CharacterBodyPush.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "Object/Character/CharacterBase.h"

namespace
{
    using CharacterBodyPush::Body;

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
}

std::optional<Body> CharacterBodyPush::MakeBody(CharacterBase& character, ColliderId id, const Collider& shape, const Vector3& startPositionDelta)
{
    Body body{};
    body.Character = &character;
    body.Id = id;
    if (!GetBodyBounds(shape, body.Center, body.Radius, body.Bottom, body.Top))
    {
        return std::nullopt;
    }
    body.Start = body.Center + startPositionDelta;
    body.Weight = character.GetMovement().GetSettings().BodyPushWeight;
    return body;
}

void CharacterBodyPush::Resolve(std::span<Body> bodies, const StageCollisionData& stage)
{
    // Body だけを X 軸で絞る。反復ごとに候補を更新し、押された先の隣人も扱う。
    std::vector<std::size_t> order;
    order.reserve(bodies.size());
    for (std::size_t index = 0; index < bodies.size(); ++index)
    {
        const Body& body = bodies[index];
        const Collider* collider = body.Character->FindCollider(body.Id);
        if (body.Character->IsAlive() && collider && collider->IsEnabled)
        {
            order.push_back(index);
        }
    }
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
