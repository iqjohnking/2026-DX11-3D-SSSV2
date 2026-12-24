#include "Graphics/Animation/SkirtCloth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Graphics/Animation/SkinningConstants.h"

#include "Math/MathUtil.h"

using namespace DirectX::SimpleMath;

namespace
{
// 数値の安定と固定刻みの設定。追従や減衰の調整値は SkirtClothSettings に置く。
constexpr float kPositionEpsilon = 1.0e-5f;
constexpr float kWeightEpsilon = 1.0e-4f;
constexpr float kLengthEpsilon = 1.0e-6f;
constexpr float kFixedStep = 1.0f / 120.0f;
constexpr int kMaxSteps = 8;
constexpr float kNormalLengthSquaredEpsilon = 1.0e-12f;
constexpr int kConstraintIterations = 3;

bool IsSameSkinSignature(const SkinnedVertex3D& a, const SkinnedVertex3D& b)
{
    for (std::size_t i = 0; i < 4; ++i)
    {
        if (a.BoneIndices[i] != b.BoneIndices[i] || std::abs(a.BoneWeights[i] - b.BoneWeights[i]) > kWeightEpsilon)
        {
            return false;
        }
    }
    return true;
}

float DressWeight(const SkinnedVertex3D& vertex, const Skeleton& skeleton)
{
    float dressWeight = 0.0f;
    for (std::size_t i = 0; i < 4; ++i)
    {
        const std::uint32_t bone = vertex.BoneIndices[i];
        const float weight = vertex.BoneWeights[i];
        if (bone < skeleton.Bones.size() && std::isfinite(weight) && weight > 0.0f &&
            skeleton.Bones[bone].Name.starts_with("Dress"))
        {
            dressWeight += weight;
        }
    }
    return std::clamp(dressWeight, 0.0f, 1.0f);
}

Vector3 SkinPosition(const SkinnedVertex3D& vertex, std::span<const Matrix> boneMatrices)
{
    Vector3 position = Vector3::Zero;
    float totalWeight = 0.0f;
    for (std::size_t i = 0; i < 4; ++i)
    {
        const std::uint32_t bone = vertex.BoneIndices[i];
        const float weight = vertex.BoneWeights[i];
        if (bone >= boneMatrices.size() || !std::isfinite(weight) || weight <= 0.0f)
        {
            continue;
        }
        position += Vector3::Transform(vertex.Vertex.Position, boneMatrices[bone]) * weight;
        totalWeight += weight;
    }
    if (totalWeight > 0.0f)
    {
        return position;
    }
    return vertex.Vertex.Position;
}

Vector3 SkinDirection(const Vector3& direction, const SkinnedVertex3D& vertex, std::span<const Matrix> boneMatrices)
{
    Vector3 result = Vector3::Zero;
    float totalWeight = 0.0f;
    for (std::size_t i = 0; i < 4; ++i)
    {
        const std::uint32_t bone = vertex.BoneIndices[i];
        const float weight = vertex.BoneWeights[i];
        if (bone >= boneMatrices.size() || !std::isfinite(weight) || weight <= 0.0f)
        {
            continue;
        }
        result += Vector3::TransformNormal(direction, boneMatrices[bone]) * weight;
        totalWeight += weight;
    }
    if (totalWeight <= 0.0f || !MathUtil::IsFinite(result) || result.LengthSquared() <= kLengthEpsilon)
    {
        return direction;
    }
    result.Normalize();
    return result;
}
}

// ===== 準備 =====

bool SkirtCloth::Initialize(
    const SkinnedMeshData& mesh,
    const Skeleton& skeleton,
    const SkirtClothSettings& settings,
    std::string& error)
{
    if (!MathUtil::IsNonNegative(settings.FollowStrength) || !MathUtil::IsNonNegative(settings.Damping) || !MathUtil::IsNonNegative(settings.Gravity) ||
        !MathUtil::IsNonNegative(settings.EdgeStiffness) || settings.EdgeStiffness > 1.0f || !MathUtil::IsNonNegative(settings.MaxDisplacement) ||
        !MathUtil::IsNonNegative(settings.MaxSpeed) || !MathUtil::IsNonNegative(settings.ResetDistance))
    {
        error = "Skirt cloth settings must be finite and not negative; edge stiffness must be at most 1.";
        return false;
    }
    // 状態を初期化してから設定を入れる。逆順だと初期化で設定が中性値へ戻る。
    *this = SkirtCloth{};
    m_Settings = settings;
    error.clear();
    if (!CopySkirtMesh(mesh, error) || !BuildParticles(skeleton, error) || !BuildEdges(error))
    {
        return false;
    }
    if (!m_RenderMesh.CreateDynamic(m_OutputVertices, m_Indices, error))
    {
        return false;
    }
    m_BoneCount = std::min(skeleton.Bones.size(), SkinningConstants::kMaxBones);
    m_IsReady = true;
    return true;
}

// ===== 毎フレーム =====

void SkirtCloth::Update(
    float deltaTime,
    std::span<const Matrix> boneMatrices,
    const Matrix& actorWorld,
    std::span<const BoundingCapsule> legCapsules)
{
    if (!m_IsReady)
    {
        return;
    }
    if (m_BoneCount == 0 || boneMatrices.size() < m_BoneCount || !MathUtil::IsFinite(actorWorld))
    {
        m_IsPoseAvailable = false;
        return;
    }
    const Matrix actorInverse = actorWorld.Invert();
    if (!MathUtil::IsFinite(actorInverse))
    {
        m_IsPoseAvailable = false;
        return;
    }
    // GPU 用の転置は不要。骨格で使う範囲だけを参照する。
    boneMatrices = boneMatrices.first(m_BoneCount);
    bool isMotionResetRequested = !m_IsPoseAvailable || !std::isfinite(deltaTime) || deltaTime < 0.0f || deltaTime > 0.1f;
    if (!UpdateAnimationTargets(boneMatrices, actorWorld, isMotionResetRequested))
    {
        m_IsPoseAvailable = false;
        return;
    }
    if (isMotionResetRequested)
    {
        ResetToTargets(legCapsules);
    }
    else
    {
        AdvanceSimulation(deltaTime, legCapsules);
    }
    UpdateRenderPositions(legCapsules);
    UpdateRenderMesh(boneMatrices, actorInverse);
    m_IsPoseAvailable = m_RenderMesh.UpdateVertices(m_OutputVertices);
}

// ===== 細部 =====

bool SkirtCloth::CopySkirtMesh(const SkinnedMeshData& mesh, std::string& error)
{
    if (mesh.Vertices.empty() || mesh.Indices.empty() || mesh.Indices.size() % 3 != 0)
    {
        error = "Skirt mesh has no valid triangles.";
        return false;
    }
    m_SourceVertices = mesh.Vertices;
    m_OutputVertices = mesh.Vertices;
    m_Indices = mesh.Indices;
    for (SkinnedVertex3D& vertex : m_OutputVertices)
    {
        if (!MathUtil::IsFinite(vertex.Vertex.Position) || !MathUtil::IsFinite(vertex.Vertex.Normal) || !MathUtil::IsFinite(vertex.Vertex.Tangent))
        {
            error = "Skirt mesh contains non-finite vertices.";
            return false;
        }
        std::fill(std::begin(vertex.BoneWeights), std::end(vertex.BoneWeights), 0.0f);
    }
    for (unsigned int index : m_Indices)
    {
        if (index >= m_SourceVertices.size())
        {
            error = "Skirt mesh vertex index is out of range.";
            return false;
        }
    }
    return true;
}

bool SkirtCloth::BuildParticles(const Skeleton& skeleton, std::string& error)
{
    // 同じ位置・ウェイトの UV 境界は粒子を共有し、動いた時の裂け目を防ぐ。
    m_VertexParticles.reserve(m_SourceVertices.size());
    for (std::size_t i = 0; i < m_SourceVertices.size(); ++i)
    {
        std::size_t particleIndex = m_Particles.size();
        for (std::size_t candidate = 0; candidate < m_Particles.size(); ++candidate)
        {
            const Particle& particle = m_Particles[candidate];
            if ((particle.BindPosition - m_SourceVertices[i].Vertex.Position).LengthSquared() <=
                kPositionEpsilon * kPositionEpsilon &&
                IsSameSkinSignature(m_SourceVertices[particle.SourceVertex], m_SourceVertices[i]))
            {
                particleIndex = candidate;
                break;
            }
        }
        if (particleIndex == m_Particles.size())
        {
            Particle particle;
            particle.SourceVertex = i;
            particle.BindPosition = m_SourceVertices[i].Vertex.Position;
            const float weight = DressWeight(m_SourceVertices[i], skeleton);
            particle.Mobility = weight * weight * (3.0f - 2.0f * weight);
            m_Particles.push_back(particle);
        }
        m_VertexParticles.push_back(particleIndex);
    }
    if (std::none_of(m_Particles.begin(), m_Particles.end(),
        [](const Particle& particle) { return particle.Mobility > 0.0f; }))
    {
        error = "Skirt mesh has no Dress bone weights.";
        return false;
    }
    return true;
}

bool SkirtCloth::BuildEdges(std::string& error)
{
    std::unordered_set<std::uint64_t> edgeKeys;
    for (std::size_t i = 0; i < m_Indices.size(); i += 3)
    {
        const std::array<std::size_t, 3> triangle =
        {
            m_VertexParticles[m_Indices[i]], m_VertexParticles[m_Indices[i + 1]], m_VertexParticles[m_Indices[i + 2]]
        };
        for (std::size_t side = 0; side < 3; ++side)
        {
            const std::size_t a = std::min(triangle[side], triangle[(side + 1) % 3]);
            const std::size_t b = std::max(triangle[side], triangle[(side + 1) % 3]);
            if (a == b)
            {
                continue;
            }
            const float restLength = (m_Particles[a].BindPosition - m_Particles[b].BindPosition).Length();
            if (!std::isfinite(restLength) || restLength <= kLengthEpsilon)
            {
                continue;
            }
            const std::uint64_t key = (static_cast<std::uint64_t>(a) << 32) | static_cast<std::uint64_t>(b);
            if (edgeKeys.insert(key).second)
            {
                m_Edges.push_back({a, b, restLength});
            }
        }
    }
    if (m_Edges.empty())
    {
        error = "Skirt mesh has no usable constraint edges.";
        return false;
    }
    return true;
}

bool SkirtCloth::UpdateAnimationTargets(std::span<const Matrix> boneMatrices, const Matrix& actorWorld, bool& isMotionResetRequested)
{
    for (Particle& particle : m_Particles)
    {
        const Vector3 modelPosition = SkinPosition(m_SourceVertices[particle.SourceVertex], boneMatrices);
        const Vector3 target = Vector3::Transform(modelPosition, actorWorld);
        if (!MathUtil::IsFinite(target))
        {
            return false;
        }
        if (m_IsPoseAvailable && (target - particle.Target).LengthSquared() > m_Settings.ResetDistance * m_Settings.ResetDistance)
        {
            isMotionResetRequested = true;
        }
        particle.Target = target;
    }
    return true;
}

void SkirtCloth::ResetToTargets(std::span<const BoundingCapsule> legCapsules)
{
    for (Particle& particle : m_Particles)
    {
        particle.Position = particle.Target;
        particle.StepTarget = particle.Target;
        particle.Velocity = Vector3::Zero;
        particle.PreviousOffset = Vector3::Zero;
    }
    m_StepLegCapsules.assign(legCapsules.begin(), legCapsules.end());
    m_Accumulator = 0.0f;
}

void SkirtCloth::AdvanceSimulation(float deltaTime, std::span<const BoundingCapsule> legCapsules)
{
    // 固定刻みと上限は V1 と同じ。大きなフレーム遅延では Update 側でリセットする。
    m_Accumulator = std::min(m_Accumulator + std::max(deltaTime, 0.0f), kFixedStep * kMaxSteps);
    int steps = 0;
    while (m_Accumulator >= kFixedStep && steps < kMaxSteps)
    {
        MoveStepTargets(kFixedStep / m_Accumulator, legCapsules);
        Step(kFixedStep);
        m_Accumulator -= kFixedStep;
        ++steps;
    }
}

// 目標と脚を、最後の刻みから現在までの間で一刻み分だけ進める。
// 全ての刻みに現在の目標を渡すと、一フレームの刻みの数によって揺れの大きさが変わる。
void SkirtCloth::MoveStepTargets(float ratio, std::span<const BoundingCapsule> legCapsules)
{
    for (Particle& particle : m_Particles)
    {
        particle.PreviousOffset = particle.Position - particle.StepTarget;
        particle.StepTarget = Vector3::Lerp(particle.StepTarget, particle.Target, ratio);
    }
    if (m_StepLegCapsules.size() != legCapsules.size())
    {
        m_StepLegCapsules.assign(legCapsules.begin(), legCapsules.end());
        return;
    }
    for (std::size_t i = 0; i < legCapsules.size(); ++i)
    {
        BoundingCapsule& capsule = m_StepLegCapsules[i];
        capsule.StartPoint = Vector3::Lerp(capsule.StartPoint, legCapsules[i].StartPoint, ratio);
        capsule.EndPoint = Vector3::Lerp(capsule.EndPoint, legCapsules[i].EndPoint, ratio);
        capsule.Radius = std::lerp(capsule.Radius, legCapsules[i].Radius, ratio);
    }
}

void SkirtCloth::Step(float stepSeconds)
{
    std::vector<Vector3> oldPositions;
    oldPositions.reserve(m_Particles.size());
    // 目標へ戻る力、減衰、重力を積分する。地形との衝突は扱わない。
    for (Particle& particle : m_Particles)
    {
        oldPositions.push_back(particle.Position);
        if (particle.Mobility <= 0.0f)
        {
            particle.Position = particle.StepTarget;
            particle.Velocity = Vector3::Zero;
            continue;
        }
        const Vector3 acceleration = (particle.StepTarget - particle.Position) * m_Settings.FollowStrength -
            particle.Velocity * m_Settings.Damping + Vector3::Down * (m_Settings.Gravity * particle.Mobility);
        particle.Velocity += acceleration * stepSeconds;
        particle.Position += particle.Velocity * stepSeconds;
    }

    // 三角形の辺長を補正し、腰などの固定点は動かさない。
    for (int iteration = 0; iteration < kConstraintIterations; ++iteration)
    {
        for (const Edge& edge : m_Edges)
        {
            Particle& a = m_Particles[edge.A];
            Particle& b = m_Particles[edge.B];
            const float mobility = a.Mobility + b.Mobility;
            if (mobility <= 0.0f)
            {
                continue;
            }
            const Vector3 delta = b.Position - a.Position;
            const float length = delta.Length();
            if (!std::isfinite(length) || length <= kLengthEpsilon)
            {
                continue;
            }
            const Vector3 correction = delta * ((length - edge.RestLength) / length * m_Settings.EdgeStiffness);
            a.Position += correction * (a.Mobility / mobility);
            b.Position -= correction * (b.Mobility / mobility);
        }
        for (Particle& particle : m_Particles)
        {
            if (particle.Mobility <= 0.0f) continue;

            PushOutOfLegs(particle.Position, &particle.Velocity, particle.StepTarget, m_StepLegCapsules);
        }
    }

    // 変位と速度の上限で、急な移動による発散を抑える。
    for (std::size_t i = 0; i < m_Particles.size(); ++i)
    {
        Particle& particle = m_Particles[i];
        if (particle.Mobility <= 0.0f || !MathUtil::IsFinite(particle.Position))
        {
            particle.Position = particle.StepTarget;
            particle.Velocity = Vector3::Zero;
            continue;
        }
        Vector3 displacement = particle.Position - particle.StepTarget;
        const float limit = m_Settings.MaxDisplacement * particle.Mobility;
        if (displacement.LengthSquared() > limit * limit)
        {
            displacement.Normalize();
            particle.Position = particle.StepTarget + displacement * limit;
        }
        particle.Velocity = (particle.Position - oldPositions[i]) / stepSeconds;
        if (!MathUtil::IsFinite(particle.Velocity))
        {
            particle.Velocity = Vector3::Zero;
        }
        else if (particle.Velocity.LengthSquared() > m_Settings.MaxSpeed * m_Settings.MaxSpeed)
        {
            particle.Velocity.Normalize();
            particle.Velocity *= m_Settings.MaxSpeed;
        }
        // 脚との接触を優先し、変位上限によって脚の中へ戻さない。
        PushOutOfLegs(particle.Position, &particle.Velocity, particle.StepTarget, m_StepLegCapsules);
    }
}

// 描画は固定刻みと同時に来ないので、直前の二刻みの間のずれを現在の目標へ足す。
// 刻みの位置をそのまま描くと、刻みのないフレームで布だけが取り残されて震える。
void SkirtCloth::UpdateRenderPositions(std::span<const BoundingCapsule> legCapsules)
{
    const float ratio = std::min(m_Accumulator / kFixedStep, 1.0f);
    for (Particle& particle : m_Particles)
    {
        particle.RenderPosition = particle.Target;
        if (particle.Mobility <= 0.0f) continue;

        particle.RenderPosition += Vector3::Lerp(particle.PreviousOffset, particle.Position - particle.StepTarget, ratio);
        // 初期化、再開、固定刻み未満のフレームでも、現在の脚から押し出す。
        for (int iteration = 0; iteration < kConstraintIterations; ++iteration)
        {
            PushOutOfLegs(particle.RenderPosition, nullptr, particle.Target, legCapsules);
        }
    }
}

void SkirtCloth::PushOutOfLegs(Vector3& position, Vector3* velocity, const Vector3& target, std::span<const BoundingCapsule> legCapsules)
{
    for (const BoundingCapsule& capsule : legCapsules)
    {
        if (!std::isfinite(capsule.Radius) || capsule.Radius <= 0.0f ||
            !MathUtil::IsFinite(capsule.StartPoint) || !MathUtil::IsFinite(capsule.EndPoint))
        {
            continue;
        }
        const Segment axis{capsule.StartPoint, capsule.EndPoint};
        Vector3 closest;
        float segmentT = 0.0f;
        const float distance = CalcPointSegmentDist(position, axis, closest, segmentT);
        if (!std::isfinite(distance) || distance > capsule.Radius + kPositionEpsilon)
        {
            continue;
        }
        Vector3 normal = position - closest;
        if (distance <= kPositionEpsilon)
        {
            // 中心線上では、目標の横方向を使う。方向がなければ一定の垂直方向を選ぶ。
            const Vector3 direction = capsule.EndPoint - capsule.StartPoint;
            normal = target - closest;
            if (direction.LengthSquared() > kLengthEpsilon)
            {
                normal -= direction * (normal.Dot(direction) / direction.LengthSquared());
            }
            if (normal.LengthSquared() <= kLengthEpsilon)
            {
                normal = direction.Cross(Vector3::Up);
            }
            if (normal.LengthSquared() <= kLengthEpsilon)
            {
                normal = Vector3::UnitX;
            }
        }
        normal.Normalize();
        if (distance < capsule.Radius)
        {
            position = closest + normal * (capsule.Radius + kPositionEpsilon);
        }
        if (!velocity) continue;

        // 接線方向の滑りは残し、脚の中へ向かう速度だけを取り除く。
        const float inwardSpeed = velocity->Dot(normal);
        if (inwardSpeed < 0.0f)
        {
            *velocity -= normal * inwardSpeed;
        }
    }
}

void SkirtCloth::UpdateRenderMesh(std::span<const Matrix> boneMatrices, const Matrix& actorInverse)
{
    for (std::size_t i = 0; i < m_OutputVertices.size(); ++i)
    {
        const SkinnedVertex3D& source = m_SourceVertices[i];
        Vertex3D& output = m_OutputVertices[i].Vertex;
        Vector3 position = Vector3::Transform(m_Particles[m_VertexParticles[i]].RenderPosition, actorInverse);
        if (!MathUtil::IsFinite(position))
        {
            position = SkinPosition(source, boneMatrices);
        }
        output.Position = position;
        output.Normal = SkinDirection(source.Vertex.Normal, source, boneMatrices);
        output.Tangent = SkinDirection(source.Vertex.Tangent, source, boneMatrices);
    }

    // 変形後の面法線を、Dress ウェイトに応じて元のアニメーション法線へ混ぜる。
    std::vector<Vector3> faceNormals(m_OutputVertices.size(), Vector3::Zero);
    for (std::size_t i = 0; i < m_Indices.size(); i += 3)
    {
        const unsigned int a = m_Indices[i];
        const unsigned int b = m_Indices[i + 1];
        const unsigned int c = m_Indices[i + 2];
        const Vector3 edgeA = m_OutputVertices[b].Vertex.Position - m_OutputVertices[a].Vertex.Position;
        const Vector3 edgeB = m_OutputVertices[c].Vertex.Position - m_OutputVertices[a].Vertex.Position;
        const Vector3 normal = edgeA.Cross(edgeB);
        if (!MathUtil::IsFinite(normal) || normal.LengthSquared() <= kNormalLengthSquaredEpsilon)
        {
            continue;
        }
        faceNormals[a] += normal;
        faceNormals[b] += normal;
        faceNormals[c] += normal;
    }
    for (std::size_t i = 0; i < m_OutputVertices.size(); ++i)
    {
        Vertex3D& output = m_OutputVertices[i].Vertex;
        Vector3 normal = output.Normal;
        Vector3 geometric = faceNormals[i];
        if (MathUtil::IsFinite(geometric) && geometric.LengthSquared() > kLengthEpsilon)
        {
            geometric.Normalize();
            if (geometric.Dot(normal) < 0.0f)
            {
                geometric = -geometric;
            }
            const float mobility = m_Particles[m_VertexParticles[i]].Mobility;
            normal = Vector3::Lerp(normal, geometric, mobility);
            if (normal.LengthSquared() > kLengthEpsilon)
            {
                normal.Normalize();
            }
        }
        output.Normal = normal;
        Vector3 tangent = output.Tangent - normal * output.Tangent.Dot(normal);
        if (MathUtil::IsFinite(tangent) && tangent.LengthSquared() > kLengthEpsilon)
        {
            tangent.Normalize();
        }
        else
        {
            tangent = output.Tangent;
        }
        output.Tangent = tangent;
    }
}
