#include "GameplayCameraController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "ObjectManager.h"
#include "CollisionSystem.h"
#include "InputActions.h"

using namespace DirectX::SimpleMath;

GameplayCameraController::GameplayCameraController(
    const ObjectManager& objects,
    const CollisionSystem& collision,
    std::weak_ptr<ObjectBase> target)
    : m_Objects(objects), m_Collision(collision), m_Target(std::move(target))
{
}

bool GameplayCameraController::SetSettings(const GameplayCameraControllerSettings& settings)
{
    if (!std::isfinite(settings.YawSpeedDegrees) || settings.YawSpeedDegrees < 0.0f ||
        !std::isfinite(settings.PitchSpeedDegrees) || settings.PitchSpeedDegrees < 0.0f ||
        !std::isfinite(settings.MouseRadiansPerPixel) || settings.MouseRadiansPerPixel < 0.0f ||
        !std::isfinite(settings.MinPitchDegrees) || !std::isfinite(settings.MaxPitchDegrees) ||
        settings.MinPitchDegrees <= -89.0f || settings.MaxPitchDegrees >= 89.0f ||
        settings.MinPitchDegrees > settings.MaxPitchDegrees || !std::isfinite(settings.InitialPitchDegrees) ||
        !std::isfinite(settings.LookAtOffset.x) || !std::isfinite(settings.LookAtOffset.y) ||
        !std::isfinite(settings.LookAtOffset.z))
        return false;
    m_Settings = settings;
    m_Pitch = std::clamp(
        m_Pitch,
        DirectX::XMConvertToRadians(settings.MinPitchDegrees),
        DirectX::XMConvertToRadians(settings.MaxPitchDegrees));
    return true;
}

bool GameplayCameraController::SetAngles(float yawDegrees, float pitchDegrees)
{
    if (!std::isfinite(yawDegrees) || !std::isfinite(pitchDegrees)) return false;
    m_Yaw = std::remainder(DirectX::XMConvertToRadians(yawDegrees), DirectX::XM_2PI);
    m_Pitch = DirectX::XMConvertToRadians(std::clamp(
        pitchDegrees,
        m_Settings.MinPitchDegrees,
        m_Settings.MaxPitchDegrees));
    m_ResetBehindTarget = false;
    return true;
}

void GameplayCameraController::ResetFromCamera(const Camera& camera)
{
    Vector3 forward = camera.GetTarget() - camera.GetPosition();
    if (forward.LengthSquared() > 1.0e-6f)
    {
        forward.Normalize();
        m_Yaw = std::atan2(forward.x, forward.z);
        m_Pitch = std::clamp(
            -std::asin(std::clamp(forward.y, -1.0f, 1.0f)),
            DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
            DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees));
    }
    // 初回・自由相機から戻る時は、追従対象の背後へ一度だけ配置する。
    m_ResetBehindTarget = true;
    m_Arm.ResetState();
}

void GameplayCameraController::Update(Camera& camera, float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;
    const auto target = m_Target.lock();
    // 生存していても、追加待ちや世界から外れた対象には追従しない。
    if (!target || !target->IsActive() || m_Objects.FindObject(target->GetId()) != target.get()) return;
    const auto input = InputActions::GetInstance();
    const bool reset = m_ResetBehindTarget || input->IsPressed(InputAction::CameraReset);
    if (reset)
    {
        // モデルの前方は -Z。背後から見た視線は役者と同じ向きになる。
        m_Yaw = std::remainder(target->GetTransform().GetRotation().y + DirectX::XM_PI, DirectX::XM_2PI);
        m_Pitch = DirectX::XMConvertToRadians(std::clamp(
            m_Settings.InitialPitchDegrees,
            m_Settings.MinPitchDegrees,
            m_Settings.MaxPitchDegrees));
        m_ResetBehindTarget = false;
    }
    else
    {
        const Vector3 look = input->GetValue(InputAction::CameraLook);
        const Vector3 mouse = input->GetValue(InputAction::MouseLookDelta);
        const float yawDelta = look.x * DirectX::XMConvertToRadians(m_Settings.YawSpeedDegrees) * deltaTime +
            mouse.x * m_Settings.MouseRadiansPerPixel;
        const float pitchDelta = look.y * DirectX::XMConvertToRadians(m_Settings.PitchSpeedDegrees) * deltaTime +
            mouse.y * m_Settings.MouseRadiansPerPixel;
        m_Yaw += m_Settings.InvertX ? -yawDelta : yawDelta;
        m_Pitch -= m_Settings.InvertY ? -pitchDelta : pitchDelta;
        m_Yaw = std::remainder(m_Yaw, DirectX::XM_2PI);
        m_Pitch = std::clamp(
            m_Pitch,
            DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
            DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees));
    }
    const Vector3 targetPosition = target->GetTransform().GetPosition();
    m_Arm.Update(targetPosition, m_Yaw, m_Pitch, m_Collision, deltaTime, reset);
    const Vector3 position = m_Arm.GetEndPosition();
    Vector3 lookAt = targetPosition + m_Settings.LookAtOffset;
    const Vector3 direction = lookAt - position;
    // 臂が支点まで縮んだ場合も、位置を動かさずに有効な視線を作る。
    if (direction.LengthSquared() < 1.0e-6f || direction.Cross(Vector3::Up).LengthSquared() < 1.0e-6f)
        lookAt = position + m_Arm.GetForwardDirection();
    camera.SetView(position, lookAt);
}
