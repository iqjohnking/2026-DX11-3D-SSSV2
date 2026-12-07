/// @file

#pragma once

#include <optional>

#include "Camera/SpringArm.h"
#include "Camera/GameplayCameraSettings.h"

/// カメラの追従方式。Orbit は旋回追従、FixedAngle は固定角度で追従する。
enum class AreaCameraMode { Orbit, FixedAngle };
enum class AreaCameraInputMode { Orbit, LookAhead, None };
enum class AreaLookAheadSpace { CameraLocal, WorldXZ };

/// 固定カメラの水平角を、ワールド XZ 上の区間に沿って変える。
struct CameraPositionYawSettings
{
    DirectX::SimpleMath::Vector3 Start{};
    DirectX::SimpleMath::Vector3 End{};
    float EndYawDegrees = 0.0f;
    bool operator==(const CameraPositionYawSettings&) const = default;
};

/// Area の追従方式、視野角、遷移の速さ、先読み位置をまとめる。
/// Area が選ぶカメラプロファイル。追従方式と操作、避障などの設定を持つ。
struct AreaCameraSettings
{
    AreaCameraMode Mode = AreaCameraMode::Orbit;
    AreaCameraInputMode InputMode = AreaCameraInputMode::Orbit;
    GameplayCameraControllerSettings Controller{};
    SpringArmSettings Arm{};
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
