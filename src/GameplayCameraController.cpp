#include "GameplayCameraController.h"

#include <algorithm>
#include <cmath>
#include "GameObjectCollection.h"
#include "CollisionSystem.h"
#include "InputActions.h"

using namespace DirectX::SimpleMath;

namespace
{
    // V1 test3d.json の ThirdPerson3D と同じ設定。多視点 Profile はこの段階では不要。
    constexpr float kDistance = 5.0f;
    constexpr float kFollowSpeed = 8.0f;
    constexpr float kFovDegrees = 50.0f;
    constexpr float kYawDegreesPerSecond = 120.0f;
    constexpr float kPitchDegreesPerSecond = 90.0f;
    constexpr float kMouseRadiansPerPixel = 0.005f;
    constexpr float kPitchLimit = DirectX::XMConvertToRadians(75.0f);
    constexpr float kInitialPitch = DirectX::XMConvertToRadians(12.0f);
    constexpr float kLookAtHeight = 1.0f;
    constexpr float kCameraHeightOffset = 1.0f;
    constexpr float kCollisionPadding = 0.15f;
}

GameplayCameraController::GameplayCameraController(const GameObjectCollection& objects,
    const CollisionSystem& collision, std::uint64_t targetId)
    : m_Objects(objects), m_Collision(collision), m_TargetId(targetId)
{
}

void GameplayCameraController::ResetFromCamera(const Camera& camera)
{
    Vector3 forward = camera.GetTarget() - camera.GetPosition();
    if (forward.LengthSquared() > 1.0e-6f)
    {
        forward.Normalize();
        m_Yaw = std::atan2(forward.x, forward.z);
        m_Pitch = std::clamp(-std::asin(std::clamp(forward.y, -1.0f, 1.0f)), -kPitchLimit, kPitchLimit);
    }
    // 初回・自由相機から戻る時は、追従対象の背後へ一度だけ配置する。
    m_ResetBehindTarget = true;
}

void GameplayCameraController::Update(Camera& camera, float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;
    const auto* target = m_Objects.FindObject(m_TargetId);
    if (!target || !target->IsActive()) return;
    const auto input = InputActions::GetInstance();
    const bool reset = m_ResetBehindTarget || input->IsPressed(InputAction::CameraReset);
    if (reset)
    {
        // モデルの前方は -Z。背後から見た視線は役者と同じ向きになる。
        m_Yaw = std::remainder(target->GetTransform().GetRotation().y + DirectX::XM_PI, DirectX::XM_2PI);
        m_Pitch = kInitialPitch;
        m_ResetBehindTarget = false;
    }
    else
    {
        const Vector3 look = input->GetValue(InputAction::CameraLook);
        const Vector3 mouse = input->GetValue(InputAction::MouseLookDelta);
        m_Yaw += look.x * DirectX::XMConvertToRadians(kYawDegreesPerSecond) * deltaTime + mouse.x * kMouseRadiansPerPixel;
        m_Pitch -= look.y * DirectX::XMConvertToRadians(kPitchDegreesPerSecond) * deltaTime + mouse.y * kMouseRadiansPerPixel;
        m_Yaw = std::remainder(m_Yaw, DirectX::XM_2PI);
        m_Pitch = std::clamp(m_Pitch, -kPitchLimit, kPitchLimit);
    }
    const Vector3 pivot = target->GetTransform().GetPosition() + Vector3::Up * kLookAtHeight;
    const Vector3 forward(std::sin(m_Yaw) * std::cos(m_Pitch), -std::sin(m_Pitch),
        std::cos(m_Yaw) * std::cos(m_Pitch));
    const Vector3 desiredPosition = pivot + Vector3::Up * kCameraHeightOffset - forward * kDistance;
    const float blend = reset ? 1.0f : 1.0f - std::exp(-kFollowSpeed * deltaTime);
    Vector3 position = Vector3::Lerp(camera.GetPosition(), desiredPosition, blend);
    // 平滑後の実際の視線区間を検査する。地形を透過してから戻す一フレームを作らない。
    const Vector3 toCamera = position - pivot;
    const float length = toCamera.Length();
    float hitT = 1.0f;
    if (length > 1.0e-6f && m_Collision.RaycastStage({pivot, position}, hitT))
        position = pivot + toCamera * std::max(hitT - kCollisionPadding / length, 0.01f);
    camera.SetPerspective(DirectX::XMConvertToRadians(kFovDegrees), 0.1f, 1000.0f);
    camera.SetView(position, pivot);
}
