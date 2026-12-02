#pragma once

#include <optional>

#include "Camera/CameraArm.h"
#include "Camera/GameplayCameraSettings.h"

// Area が選ぶカメラプロファイル。カメラ側の設定を組み合わせて保持する。
enum class AreaCameraMode { Orbit, FixedAngle };
enum class AreaCameraInputMode { Orbit, LookAhead, None };
enum class AreaLookAheadSpace { CameraLocal, WorldXZ };

// 固定カメラの水平角を、ワールド XZ 上の区間に沿って変える。
struct CameraPositionYawSettings
{
    DirectX::SimpleMath::Vector3 Start{};
    DirectX::SimpleMath::Vector3 End{};
    float EndYawDegrees = 0.0f;
    bool operator==(const CameraPositionYawSettings&) const = default;
};

struct AreaCameraSettings
{
    AreaCameraMode Mode = AreaCameraMode::Orbit;
    AreaCameraInputMode InputMode = AreaCameraInputMode::Orbit;
    GameplayCameraControllerSettings Controller{};
    CameraArmSettings Arm{};
    float FieldOfViewDegrees = 50.0f;
    float YawDegrees = 0.0f;
    std::optional<CameraPositionYawSettings> PositionYaw;
    float PitchDegrees = 12.0f;
    float AngleSmoothSpeed = 8.0f;
    float FieldOfViewSmoothSpeed = 2.0f;
    AreaLookAheadSpace LookAheadSpace = AreaLookAheadSpace::CameraLocal;
    DirectX::SimpleMath::Vector2 LookAheadMaxOffset{2.0f, 1.0f};
    float LookAheadSmoothSpeed = 6.0f;
};
