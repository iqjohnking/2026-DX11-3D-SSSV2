#include "Camera/CameraShotPlayer.h"

#include <algorithm>
#include <cmath>

#include "Camera/Camera.h"
#include "Object/Character/PlayableCharacterBase.h"

using DirectX::SimpleMath::Vector3;

// ===== 開始 =====

void CameraShotPlayer::StartShot(const CameraShotSettings& shot, const Camera& camera, const PlayableCharacterBase* player,
    bool isHeldThroughRun, const CharacterBase* owner,
    std::optional<Vector3> focusTarget)
{
    // 別のフレームで始まった運鏡は置き換え、今の重みを新しい運鏡へ引き継ぐ。同じフレームの運鏡は並べて働かせる。
    if (m_ShotFrame != m_Frame || m_Shots.empty())
    {
        float carryWeight = 0.0f;
        for (const ActiveShot& active : m_Shots)
        {
            carryWeight = std::max(carryWeight, active.Weight);
        }
        // ゼロから入る場合は、直前の構図を同じ時間で消して切替時の跳ねを防ぐ。
        if (shot.IsBlendedFromZero && shot.BlendInSeconds > 0.0f)
        {
            for (ActiveShot& previous : m_Shots)
            {
                previous.IsReleased = true;
                previous.Seconds = 0.0f;
                previous.StartWeight = previous.Weight;
                previous.Settings.BlendOutSeconds = shot.BlendInSeconds;
                previous.Settings.IsRealTime = shot.IsRealTime;
            }
        }
        else
        {
            m_Shots.clear();
        }
        m_ShotCarryWeight = carryWeight;
        m_ShotFrame = m_Frame;
    }
    ActiveShot active;
    active.Settings = shot;
    if (shot.CharacterRelative.has_value())
    {
        active.HorizontalForward = camera.GetTarget() - camera.GetPosition();
        active.HorizontalForward.y = 0.0f;
        active.HorizontalForward.Normalize();
        const auto& view = *shot.CharacterRelative;
        if (view.IsTargetAxisEnabled && player && focusTarget.has_value())
        {
            Vector3 axis = *focusTarget - player->GetWorldPosition();
            axis.y = 0.0f;
            if (axis.LengthSquared() > 1.0e-6f)
            {
                active.HasTargetAxis = true;
                active.AxisLookOffset = axis * view.TargetRatio;
                axis.Normalize();
                const Vector3 right = Vector3::Up.Cross(axis);
                const float angle = DirectX::XMConvertToRadians(view.AxisAngleDegrees);
                const float side = right.Dot(active.HorizontalForward) < 0.0f ? -1.0f : 1.0f;
                active.HorizontalForward = axis * std::cos(angle) + right * (side * std::sin(angle));
            }
        }
    }
    active.Owner = owner;
    active.FocusTarget = focusTarget;
    active.IsHeldThroughRun = isHeldThroughRun;
    active.StartWeight = shot.IsBlendedFromZero ? 0.0f : m_ShotCarryWeight;
    active.Weight = active.StartWeight;
    m_Shots.push_back(active);
}

// ===== 毎フレーム =====

void CameraShotPlayer::UpdateShots(float gameDeltaTime, float realDeltaTime)
{
    ++m_Frame;
    for (ActiveShot& active : m_Shots)
    {
        const CameraShotSettings& settings = active.Settings;
        active.Seconds += settings.IsRealTime ? realDeltaTime : gameDeltaTime;
        if (!active.IsReleased && !active.IsHeldThroughRun && !settings.IsHeldUntilActionEnd &&
            active.Seconds >= settings.BlendInSeconds + settings.HoldSeconds)
        {
            const float overflowSeconds = active.Seconds - (settings.BlendInSeconds + settings.HoldSeconds);
            active.IsReleased = true;
            active.StartWeight = 1.0f;
            active.Seconds = overflowSeconds;
        }
        const float blendSeconds = active.IsReleased ? settings.BlendOutSeconds : settings.BlendInSeconds;
        const float targetWeight = active.IsReleased ? 0.0f : 1.0f;
        float ratio = (blendSeconds > 0.0f) ? std::min(active.Seconds / blendSeconds, 1.0f) : 1.0f;
        ratio = ratio * ratio * (3.0f - 2.0f * ratio);
        active.Weight = active.StartWeight + (targetWeight - active.StartWeight) * ratio;
    }
    std::erase_if(m_Shots, [](const ActiveShot& active) { return active.IsReleased && active.Weight <= 0.0f; });
}

// ===== 終了 =====

void CameraShotPlayer::ReleaseShots(ShotRelease release, const CharacterBase* owner)
{
    for (ActiveShot& active : m_Shots)
    {
        if (active.IsReleased || active.Owner != owner) continue;
        if (release == ShotRelease::ExceptRun && active.IsHeldThroughRun) continue;
        if (release == ShotRelease::RunOnly && !active.IsHeldThroughRun) continue;

        active.IsReleased = true;
        active.Seconds = 0.0f;
        active.StartWeight = active.Weight;
    }
}

// ===== 細部 =====

bool CameraShotPlayer::IsFacingTarget() const
{
    return std::ranges::any_of(m_Shots, [](const ActiveShot& active) { return active.HasTargetAxis && !active.IsReleased; });
}

CameraShotOffset CameraShotPlayer::GetShotOffset() const
{
    CameraShotOffset total{};
    for (const ActiveShot& active : m_Shots)
    {
        const CameraShotOffset& offset = active.Settings.Offset;
        if (active.Settings.CharacterRelative.has_value()) continue;
        const float weight = active.Weight;
        total.Position += offset.Position * weight;
        total.LookAt += offset.LookAt * weight;
        total.ArmLength += offset.ArmLength * weight;
        total.FieldOfViewDegrees += offset.FieldOfViewDegrees * weight;
        total.YawDegrees += offset.YawDegrees * weight;
        total.PitchDegrees += offset.PitchDegrees * weight;
    }
    return total;
}

bool CameraShotPlayer::ApplyCharacterRelative(Camera& camera, const Vector3& origin) const
{
    bool isActive = false;
    for (const ActiveShot& active : m_Shots)
    {
        if (!active.Settings.CharacterRelative.has_value() || active.Weight <= 0.0f) continue;

        const auto& view = *active.Settings.CharacterRelative;
        const Vector3 position = origin + Vector3::Up * view.Height - active.HorizontalForward * view.Distance;
        const Vector3 target = origin + Vector3::Up * view.LookAtHeight + active.AxisLookOffset;
        Vector3 eye = Vector3::Lerp(camera.GetPosition(), position, active.Weight);
        if (active.HasTargetAxis && active.Weight < 1.0f)
        {
            Vector3 forward = origin - camera.GetPosition();
            forward.y = 0.0f;
            const float distance = forward.Length();
            if (distance > 1.0e-4f)
            {
                const float yaw = std::atan2(forward.x, forward.z);
                const float desired = std::atan2(active.HorizontalForward.x, active.HorizontalForward.z);
                const float angle = yaw + std::remainder(desired - yaw, DirectX::XM_2PI) * active.Weight;
                const float radius = std::lerp(distance, view.Distance, active.Weight);
                eye.x = origin.x - std::sin(angle) * radius;
                eye.z = origin.z - std::cos(angle) * radius;
            }
        }
        const Vector3 lookAt = Vector3::Lerp(camera.GetTarget(), target, active.Weight);
        if (!camera.SetView(eye, lookAt)) continue;

        const float fov = std::lerp(camera.GetFieldOfView(), DirectX::XMConvertToRadians(view.FieldOfViewDegrees), active.Weight);
        camera.SetPerspective(fov, camera.GetNearPlane(), camera.GetFarPlane());
        isActive = true;
    }
    return isActive;
}

void CameraShotPlayer::ApplyRenderOffsets(Camera& camera, const PlayableCharacterBase& player) const
{
    if (m_Shots.empty()) return;

    float roll = 0.0f;
    float reduction = 0.0f;
    Vector3 shift = Vector3::Zero;
    for (const ActiveShot& active : m_Shots)
    {
        const CameraShotOffset& offset = active.Settings.Offset;
        roll += offset.RollDegrees * active.Weight;
        if (active.Settings.CharacterRelative.has_value()) continue;
        reduction += offset.FieldOfViewReduction * active.Weight;
        if (offset.TargetFocus <= 0.0f) continue;

        const auto target = active.FocusTarget.has_value() ? active.FocusTarget : player.GetLockOnTargetPosition();
        if (!target.has_value()) continue;

        const BoundingCapsule& body = player.GetMovement().GetCapsule();
        const Vector3 center = (body.StartPoint + body.EndPoint) * 0.5f;
        const Vector3 midpoint = (center + *target) * 0.5f;
        shift += (midpoint - camera.GetTarget()) * (offset.TargetFocus * active.Weight);
    }
    if (shift.LengthSquared() > 0.0f)
    {
        // 背後の相手に向かって反転しないよう、視線に垂直な成分だけを使う。
        Vector3 forward = camera.GetTarget() - camera.GetPosition();
        forward.Normalize();
        shift -= forward * shift.Dot(forward);
        camera.SetView(camera.GetPosition(), camera.GetTarget() + shift);
    }
    if (reduction > 0.0f)
    {
        const float fov = camera.GetFieldOfView() * (1.0f - std::min(reduction, 0.9f));
        camera.SetPerspective(fov, camera.GetNearPlane(), camera.GetFarPlane());
    }
    camera.SetRoll(DirectX::XMConvertToRadians(roll));
}
