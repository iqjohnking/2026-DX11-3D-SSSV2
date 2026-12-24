#include "Graphics/Animation/BoneSpringChain.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace
{
    // フレームレートで揺れ方が変わらないよう、1 フレームをこの長さ以下の刻みに分けて積分する。
    constexpr float kMaxStepSeconds = 1.0f / 120.0f;
    // 一度に積分する時間の上限。読み込み直後などの長いフレームで刻みを増やし過ぎない。
    constexpr float kMaxFrameSeconds = 0.1f;
    constexpr float kEpsilon = 1.0e-6f;

    Vector3 ToLocalDirection(const Vector3& worldPoint, const Matrix& worldInverse)
    {
        Vector3 direction = Vector3::Transform(worldPoint, worldInverse);
        direction.Normalize();
        return direction;
    }
}

bool BoneSpringChain::Initialize(
    const Skeleton& skeleton,
    std::span<const char* const> boneNames,
    const BoneSpringSettings& settings,
    std::string& error)
{
    m_Joints.clear();
    m_Settings = settings;
    m_IsMotionValid = false;
    if (boneNames.size() < 2)
    {
        error = "BoneSpringChain needs at least two bones.";
        return false;
    }

    for (const char* name : boneNames)
    {
        const int nodeIndex = skeleton.FindNodeIndex(name);
        if (nodeIndex < 0)
        {
            error = "BoneSpringChain is missing the node: " + std::string(name);
            return false;
        }
        if (!m_Joints.empty() && skeleton.Nodes[nodeIndex].ParentIndex != m_Joints.back().NodeIndex)
        {
            error = "BoneSpringChain bones are not parent and child: " + std::string(name);
            return false;
        }
        if (!m_Joints.empty())
        {
            m_Joints.back().Length = skeleton.Nodes[nodeIndex].Local.Translation().Length();
            if (m_Joints.back().Length <= kEpsilon)
            {
                error = "BoneSpringChain bone has no length before: " + std::string(name);
                return false;
            }
        }
        Joint joint;
        joint.NodeIndex = nodeIndex;
        m_Joints.push_back(joint);
    }
    // 末端の骨には子がないため、一つ手前の長さを使う。
    m_Joints.back().Length = m_Joints[m_Joints.size() - 2].Length;
    return true;
}

void BoneSpringChain::Advance(Joint& joint, const Vector3& target, float deltaTime) const
{
    if (!m_IsMotionValid)
    {
        joint.Offset = Vector3::Zero;
        joint.OffsetVelocity = Vector3::Zero;
        joint.PreviousTarget = target;
        joint.TargetVelocity = Vector3::Zero;
        return;
    }
    if (deltaTime <= 0.0f) return;

    // 速度は実際に経過した時間で求める。短く切った時間で割ると、低いフレームレートで速く見積もってしまう。
    const Vector3 targetVelocity = (target - joint.PreviousTarget) / deltaTime;
    // 目標の速度そのものではなく速度の変化だけを受けるので、等速移動では揺れが残らない。
    joint.OffsetVelocity -= (targetVelocity - joint.TargetVelocity) * m_Settings.Inertia;
    joint.PreviousTarget = target;
    joint.TargetVelocity = targetVelocity;

    const float frameSeconds = std::min(deltaTime, kMaxFrameSeconds);
    const int steps = std::max(1, static_cast<int>(std::ceil(frameSeconds / kMaxStepSeconds)));
    const float stepSeconds = frameSeconds / static_cast<float>(steps);
    const float damping = std::exp(-m_Settings.DampingRatePerSecond * stepSeconds);
    for (int index = 0; index < steps; ++index)
    {
        joint.OffsetVelocity -= joint.Offset * (m_Settings.Stiffness * stepSeconds);
        joint.OffsetVelocity *= damping;
        joint.Offset += joint.OffsetVelocity * stepSeconds;
    }
}

void BoneSpringChain::PushOutOfColliders(
    Joint& joint,
    const Vector3& target,
    std::span<const BoundingCapsule> colliders) const
{
    for (const BoundingCapsule& capsule : colliders)
    {
        const Vector3 tip = target + joint.Offset;
        const Segment axis{capsule.StartPoint, capsule.EndPoint};
        Vector3 closest;
        float segmentT = 0.0f;
        const float distance = CalcPointSegmentDist(tip, axis, closest, segmentT);
        if (distance >= capsule.Radius || distance <= kEpsilon) continue;

        const Vector3 normal = (tip - closest) / distance;
        joint.Offset = closest + normal * capsule.Radius - target;
        // 接線方向の揺れは残し、脚の中へ向かう分だけを消す。
        const float inwardSpeed = joint.OffsetVelocity.Dot(normal);
        if (inwardSpeed < 0.0f)
        {
            joint.OffsetVelocity -= normal * inwardSpeed;
        }
    }
}

void BoneSpringChain::Apply(
    const Skeleton& skeleton,
    std::vector<Matrix>& localPose,
    const Matrix& actorWorld,
    float deltaTime,
    std::span<const BoundingCapsule> colliders)
{
    if (m_Joints.empty() || localPose.size() != skeleton.Nodes.size()) return;

    // 鎖の根元の親のワールド行列を求める。
    Matrix parentWorld = Matrix::Identity;
    for (int node = skeleton.Nodes[m_Joints.front().NodeIndex].ParentIndex; node >= 0; node = skeleton.Nodes[node].ParentIndex)
    {
        parentWorld *= localPose[node];
    }
    parentWorld *= skeleton.RootInverse * actorWorld;

    const float maxRadians = DirectX::XMConvertToRadians(m_Settings.MaxDegrees);
    const float maxSine = std::sin(maxRadians);
    const float maxCosine = std::cos(maxRadians);
    for (Joint& joint : m_Joints)
    {
        Matrix& local = localPose[joint.NodeIndex];
        const Matrix world = local * parentWorld;
        const Matrix worldInverse = world.Invert();
        const Vector3 restTip = Vector3::UnitY * joint.Length;
        const Vector3 target = Vector3::Transform(restTip, world);
        Advance(joint, target, deltaTime);

        const Vector3 swungDirection = ToLocalDirection(target + joint.Offset, worldInverse);
        if (swungDirection.y < maxCosine)
        {
            // 上限の位置へ戻し、次の揺れが上限の外から始まらないようにする。
            Vector3 side(swungDirection.x, 0.0f, swungDirection.z);
            side.Normalize();
            const Vector3 limitedTip = (Vector3::UnitY * maxCosine + side * maxSine) * joint.Length;
            joint.Offset = Vector3::Transform(limitedTip, world) - target;
            joint.OffsetVelocity = Vector3::Zero;
        }
        PushOutOfColliders(joint, target, colliders);

        // 揺れた先端を骨の空間へ戻し、骨の向きからの回転にする。
        const Vector3 direction = ToLocalDirection(target + joint.Offset, worldInverse);
        const Vector3 cross = Vector3::UnitY.Cross(direction);
        const float sine = cross.Length();
        if (sine > kEpsilon)
        {
            const float angle = std::atan2(sine, direction.y);
            const Quaternion rotation = Quaternion::CreateFromAxisAngle(cross / sine, angle);
            local = Matrix::CreateFromQuaternion(rotation) * local;
        }
        // 子の骨は揺れた後の親に付いていく。
        parentWorld = local * parentWorld;
    }
    m_IsMotionValid = true;
}
