#include "GameplayCameraController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "ObjectManager.h"
#include "CollisionSystem.h"
#include "InputActions.h"

using namespace DirectX::SimpleMath;

namespace
{
    bool IsValidControllerSettings(const GameplayCameraControllerSettings& settings)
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
        return true;
    }

    float Blend(float speed, float deltaTime)
    {
        return (speed > 0.0f) ? 1.0f - std::exp(-speed * deltaTime) : 1.0f;
    }
}

bool GameplayCameraController::IsValidAreaCameraSettings(const AreaCameraSettings& settings)
{
    if (!IsValidControllerSettings(settings.Controller) ||
        (settings.Mode != AreaCameraMode::Orbit && settings.Mode != AreaCameraMode::FixedAngle) ||
        (settings.InputMode != AreaCameraInputMode::Orbit && settings.InputMode != AreaCameraInputMode::LookAhead &&
            settings.InputMode != AreaCameraInputMode::None) ||
        (settings.Mode == AreaCameraMode::FixedAngle && settings.InputMode == AreaCameraInputMode::Orbit) ||
        !std::isfinite(settings.FieldOfViewDegrees) || settings.FieldOfViewDegrees < 1.0f || settings.FieldOfViewDegrees > 179.0f ||
        !std::isfinite(settings.YawDegrees) || !std::isfinite(settings.PitchDegrees) ||
        settings.PitchDegrees < -88.0f || settings.PitchDegrees > 88.0f ||
        !std::isfinite(settings.AngleSmoothSpeed) || settings.AngleSmoothSpeed < 0.0f ||
        !std::isfinite(settings.FieldOfViewSmoothSpeed) || settings.FieldOfViewSmoothSpeed < 0.0f ||
        (settings.LookAheadSpace != AreaLookAheadSpace::CameraLocal && settings.LookAheadSpace != AreaLookAheadSpace::WorldXZ) ||
        !std::isfinite(settings.LookAheadMaxOffset.x) || settings.LookAheadMaxOffset.x < 0.0f ||
        !std::isfinite(settings.LookAheadMaxOffset.y) || settings.LookAheadMaxOffset.y < 0.0f ||
        !std::isfinite(settings.LookAheadSmoothSpeed) || settings.LookAheadSmoothSpeed < 0.0f)
        return false;
    CameraArm arm;
    return arm.SetSettings(settings.Arm);
}

bool GameplayCameraController::ApplyAreaCameraSettings(const AreaCameraSettings& settings)
{
    if (!IsValidAreaCameraSettings(settings)) return false;
    // Arm の検証も終えてから、Controller と実際の Arm をまとめて更新する。
    CameraArm nextArm = m_Arm;
    if (!nextArm.SetSettings(settings.Arm) || !SetSettings(settings.Controller)) return false;
    m_Arm = nextArm;
    m_AreaSettings = settings;
    m_LookAheadOffset = Vector3::Zero;
    m_FovTransition = true;
    return true;
}

AreaCameraSettings GameplayCameraController::GetAreaCameraSettings() const
{
    AreaCameraSettings settings = m_AreaSettings;
    settings.Controller = m_Settings;
    settings.Arm = m_Arm.GetSettings();
    return settings;
}

GameplayCameraController::GameplayCameraController(
    const ObjectManager& objects,
    const CollisionSystem& collision,
    std::weak_ptr<ObjectBase> target)
    : m_Objects(objects), m_Collision(collision), m_Target(std::move(target))
{
}

bool GameplayCameraController::SetSettings(const GameplayCameraControllerSettings& settings)
{
    if (!IsValidControllerSettings(settings)) return false;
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
    const std::shared_ptr<ObjectBase> target = m_Target.lock();
    // 生存していても、追加待ちや世界から外れた対象には追従しない。
    if (!target || !target->IsActive() || m_Objects.FindObject(target->GetId()) != target.get()) return;
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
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
        if (m_AreaSettings.Mode == AreaCameraMode::FixedAngle)
        {
            m_Yaw = DirectX::XMConvertToRadians(m_AreaSettings.YawDegrees);
            m_Pitch = DirectX::XMConvertToRadians(m_AreaSettings.PitchDegrees);
        }
    }
    else if (m_AreaSettings.Mode == AreaCameraMode::FixedAngle)
    {
        const float blend = Blend(m_AreaSettings.AngleSmoothSpeed, deltaTime);
        const float targetYaw = DirectX::XMConvertToRadians(m_AreaSettings.YawDegrees);
        m_Yaw += std::remainder(targetYaw - m_Yaw, DirectX::XM_2PI) * blend;
        m_Pitch += (DirectX::XMConvertToRadians(m_AreaSettings.PitchDegrees) - m_Pitch) * blend;
    }
    else if (m_AreaSettings.InputMode == AreaCameraInputMode::Orbit)
    {
        Vector3 look = input->GetValue(InputAction::CameraLook);
        Vector3 mouse = input->GetValue(InputAction::MouseLookDelta);
        // Area の基準値は書き換えず、プレイヤーの入力倍率を各入力元へ加える。
        look.x *= m_PlayerPreferences.LookSensitivity * (m_PlayerPreferences.InvertLookX ? -1.0f : 1.0f);
        look.y *= m_PlayerPreferences.LookSensitivity * (m_PlayerPreferences.InvertLookY ? -1.0f : 1.0f);
        mouse.x *= m_PlayerPreferences.MouseSensitivity * (m_PlayerPreferences.InvertMouseX ? -1.0f : 1.0f);
        mouse.y *= m_PlayerPreferences.MouseSensitivity * (m_PlayerPreferences.InvertMouseY ? -1.0f : 1.0f);
        const float yawDelta = look.x * DirectX::XMConvertToRadians(m_Settings.YawSpeedDegrees) * deltaTime +
            mouse.x * m_Settings.MouseRadiansPerPixel;
        const float pitchDelta = look.y * DirectX::XMConvertToRadians(m_Settings.PitchSpeedDegrees) * deltaTime +
            mouse.y * m_Settings.MouseRadiansPerPixel;
        m_Yaw += (m_Settings.InvertX) ? -yawDelta : yawDelta;
        m_Pitch -= (m_Settings.InvertY) ? -pitchDelta : pitchDelta;
        m_Yaw = std::remainder(m_Yaw, DirectX::XM_2PI);
        m_Pitch = std::clamp(
            m_Pitch,
            DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
            DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees));
    }
    Vector3 desiredLookAhead = Vector3::Zero;
    if (m_AreaSettings.InputMode == AreaCameraInputMode::LookAhead)
    {
        Vector3 look = input->GetValue(InputAction::CameraLook);
        Vector3 mouse = input->GetValue(InputAction::MouseLookDelta);
        // Area の基準値は書き換えず、プレイヤーの入力倍率を各入力元へ加える。
        look.x *= m_PlayerPreferences.LookSensitivity * (m_PlayerPreferences.InvertLookX ? -1.0f : 1.0f);
        look.y *= m_PlayerPreferences.LookSensitivity * (m_PlayerPreferences.InvertLookY ? -1.0f : 1.0f);
        mouse.x *= m_PlayerPreferences.MouseSensitivity * (m_PlayerPreferences.InvertMouseX ? -1.0f : 1.0f);
        mouse.y *= m_PlayerPreferences.MouseSensitivity * (m_PlayerPreferences.InvertMouseY ? -1.0f : 1.0f);
        // 絶対位置の偏移なので秒数を掛けない。マウスは相対移動分を補助入力にする。
        const float horizontal = std::clamp(look.x + mouse.x * m_Settings.MouseRadiansPerPixel, -1.0f, 1.0f) *
            ((m_Settings.InvertX) ? -1.0f : 1.0f);
        const float vertical = std::clamp(look.y + mouse.y * m_Settings.MouseRadiansPerPixel, -1.0f, 1.0f) *
            ((m_Settings.InvertY) ? -1.0f : 1.0f);
        if (m_AreaSettings.LookAheadSpace == AreaLookAheadSpace::WorldXZ)
            desiredLookAhead = {horizontal * m_AreaSettings.LookAheadMaxOffset.x, 0.0f,
                vertical * m_AreaSettings.LookAheadMaxOffset.y};
        else
        {
            const Vector3 right{std::cos(m_Yaw), 0.0f, -std::sin(m_Yaw)};
            const Vector3 forward{std::sin(m_Yaw) * std::cos(m_Pitch), -std::sin(m_Pitch),
                std::cos(m_Yaw) * std::cos(m_Pitch)};
            desiredLookAhead = right * (horizontal * m_AreaSettings.LookAheadMaxOffset.x) +
                forward.Cross(right) * (vertical * m_AreaSettings.LookAheadMaxOffset.y);
        }
    }
    m_LookAheadOffset = Vector3::Lerp(m_LookAheadOffset, desiredLookAhead,
        Blend(m_AreaSettings.LookAheadSmoothSpeed, deltaTime));
    const Vector3 targetPosition = target->GetTransform().GetPosition() + m_LookAheadOffset;
    m_Arm.Update(targetPosition, m_Yaw, m_Pitch, m_Collision, deltaTime, reset);
    const Vector3 position = m_Arm.GetEndPosition();
    // 注視点だけ先行させると、大きな俯角で視線の水平向きが不安定になる。
    Vector3 lookAt = m_Arm.GetPivot() + m_Settings.LookAtOffset - m_Arm.GetSettings().TargetOffset;
    const Vector3 direction = lookAt - position;
    // 臂が支点まで縮んだ場合も、位置を動かさずに有効な視線を作る。
    if (direction.LengthSquared() < 1.0e-6f || direction.Cross(Vector3::Up).LengthSquared() < 1.0e-6f)
        lookAt = position + m_Arm.GetForwardDirection();
    camera.SetView(position, lookAt);
    if (m_FovTransition)
    {
        const float desiredFov = DirectX::XMConvertToRadians(m_AreaSettings.FieldOfViewDegrees);
        float fov = camera.GetFieldOfView() + (desiredFov - camera.GetFieldOfView()) *
            Blend(m_AreaSettings.FieldOfViewSmoothSpeed, deltaTime);
        if (reset || std::abs(fov - desiredFov) < 1.0e-5f)
        {
            fov = desiredFov;
            m_FovTransition = false;
        }
        camera.SetPerspective(fov, camera.GetNearPlane(), camera.GetFarPlane());
    }
}
