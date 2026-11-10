#pragma once

#include <span>
#include <string>
#include <vector>

#include "Collision/CollisionGeometry.h"
#include "Graphics/Animation/Skeleton.h"

// 骨の鎖の揺れ方。Inertia は根元の速度変化を先端の揺れへ伝える割合。
struct BoneSpringSettings
{
    float Stiffness = 0.0f;
    float DampingRatePerSecond = 0.0f;
    float Inertia = 0.0f;
    float MaxDegrees = 0.0f;
};

// アニメーション後の姿勢へ、骨の先端の遅れと揺れを重ねる。一定速度の移動では揺れない。
class BoneSpringChain final
{
public:
    // boneNames は根元から先端へ、親子が連続した順に指定する。骨の向きは +Y。
    bool Initialize(
        const Skeleton& skeleton,
        std::span<const char* const> boneNames,
        const BoneSpringSettings& settings,
        std::string& error);
    // 瞬間移動の後など、前回の位置から続けてはいけないときに呼ぶ。
    void ResetMotion() { m_IsMotionValid = false; }
#if defined(_DEBUG)
    // 編集画面から揺れ方だけを差し替える。骨の構成と今の揺れは保つ。
    const BoneSpringSettings& GetSettings() const { return m_Settings; }
    void SetSettings(const BoneSpringSettings& settings) { m_Settings = settings; }
#endif
    // Animator の再生更新の後に毎回呼ぶ。deltaTime が 0 なら揺れを進めず、今の揺れだけを姿勢へ重ねる。
    // colliders はワールド空間。骨の先端を外へ押し出し、MaxDegrees より優先する。
    void Apply(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& localPose,
        const DirectX::SimpleMath::Matrix& actorWorld,
        float deltaTime,
        std::span<const BoundingCapsule> colliders = {});

private:
    struct Joint
    {
        int NodeIndex = -1;
        float Length = 0.0f;
        // 目標の先端からのずれ（ワールド空間）。
        DirectX::SimpleMath::Vector3 Offset{};
        DirectX::SimpleMath::Vector3 OffsetVelocity{};
        DirectX::SimpleMath::Vector3 PreviousTarget{};
        DirectX::SimpleMath::Vector3 TargetVelocity{};
    };
    void Advance(Joint& joint, const DirectX::SimpleMath::Vector3& target, float step, float damping) const;
    void PushOutOfColliders(
        Joint& joint,
        const DirectX::SimpleMath::Vector3& target,
        std::span<const BoundingCapsule> colliders) const;

    BoneSpringSettings m_Settings{};
    std::vector<Joint> m_Joints;
    bool m_IsMotionValid = false;
};
