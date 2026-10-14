#pragma once

#include <optional>
#include "CollisionGeometry.h"
#include "StageCollisionData.h"

class Transform;

// キャラクターの重力・接地・地形との移動解算。入力・相機・アニメーションは扱わない。
// 永続する位置は ObjectBase の Transform だけが持つ。
class CharacterMovementComponent final
{
public:
    struct Settings
    {
        float Gravity = -24.0f;
        float JumpVelocity = 8.5f;
    };
    const Settings& GetSettings() const { return m_Settings; }
    bool SetSettings(const Settings& settings);
    void SetLocalBounds(const BoundingBoxAABB& bounds) { m_LocalBounds = bounds; }
    void Update(Transform& transform, const StageCollisionData& collision,
        const Vector3& horizontalDisplacement, bool jumpRequested, float deltaTime,
        std::optional<float> airJumpVelocity = std::nullopt);
    bool IsGrounded() const { return m_IsGrounded; }
    bool DidLandThisFrame() const { return m_LandedThisFrame; }
    bool DidJumpThisFrame() const { return m_JumpedThisFrame; }
    bool DidDoubleJumpThisFrame() const { return m_DoubleJumpedThisFrame; }
    // 移動前の足元。二段ジャンプの演出を、その場に残すために使う。
    const Vector3& GetJumpStartPosition() const { return m_JumpStartPosition; }
    float GetVerticalVelocity() const { return m_VerticalVelocity; }
    const BoundingCapsule& GetCapsule() const { return m_Capsule; }

private:
    struct MovementStep;
    Settings m_Settings{};
    BoundingBoxAABB m_LocalBounds{{-0.3f, 0.0f, -0.3f}, {0.3f, 1.8f, 0.3f}};
    BoundingCapsule m_Capsule{};
    float m_VerticalVelocity = 0.0f;
    bool m_IsGrounded = false;
    bool m_LandedThisFrame = false;
    bool m_JumpedThisFrame = false;
    bool m_DoubleJumpedThisFrame = false;
    Vector3 m_JumpStartPosition{};
    bool m_HasPhysicsFrame = false;
};
