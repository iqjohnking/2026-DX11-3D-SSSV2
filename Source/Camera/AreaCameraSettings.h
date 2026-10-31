#pragma once

#include "Camera/CameraArm.h"
#include "Camera/GameplayCameraSettings.h"

// Area が選ぶカメラプロファイル。カメラ側の設定を組み合わせて保持する。
enum class AreaCameraMode { Orbit, FixedAngle };
enum class AreaCameraInputMode { Orbit, LookAhead, None };
enum class AreaLookAheadSpace { CameraLocal, WorldXZ };

struct AreaCameraSettings
{
    AreaCameraMode Mode = AreaCameraMode::Orbit;
    AreaCameraInputMode InputMode = AreaCameraInputMode::Orbit;
    GameplayCameraControllerSettings Controller{};
    CameraArmSettings Arm{};
    float FieldOfViewDegrees = 50.0f;
    float YawDegrees = 0.0f;
    float PitchDegrees = 12.0f;
    float AngleSmoothSpeed = 8.0f;
    float FieldOfViewSmoothSpeed = 2.0f;
    AreaLookAheadSpace LookAheadSpace = AreaLookAheadSpace::CameraLocal;
    DirectX::SimpleMath::Vector2 LookAheadMaxOffset{2.0f, 1.0f};
    float LookAheadSmoothSpeed = 6.0f;
};
