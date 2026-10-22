#pragma once

#include <SimpleMath.h>
#include "CameraArm.h"
#include "SceneLightingSettings.h"

// ステージの Area が切り替える移動・カメラ・光源の設定。ステージ JSON、エディター、実行側で共用する。

// ===== 移動 =====
enum class AreaMovementMode { Free3D, SideAxis, TopDown2D, Rail };

struct AreaMovementSettings
{
    AreaMovementMode Mode = AreaMovementMode::Free3D;
    DirectX::SimpleMath::Vector3 MoveAxis{1.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Vector3 RailPoint{};
    DirectX::SimpleMath::Vector3 RailAxis{1.0f, 0.0f, 0.0f};
    bool EnableRailAlign = false;
    float RailAlignSpeed = 4.0f;
    float DirectionHoldSeconds = 3.0f;
    float DirectionHoldBreakAngleDegrees = 15.0f;
    bool operator==(const AreaMovementSettings&) const = default;
};

// ===== 相機 =====
enum class AreaCameraMode { Orbit, FixedAngle };
enum class AreaCameraInputMode { Orbit, LookAhead, None };
enum class AreaLookAheadSpace { CameraLocal, WorldXZ };

struct GameplayCameraControllerSettings
{
    float YawSpeedDegrees = 120.0f;
    float PitchSpeedDegrees = 90.0f;
    float MouseRadiansPerPixel = 0.005f;
    float MinPitchDegrees = -75.0f;
    float MaxPitchDegrees = 75.0f;
    float InitialPitchDegrees = 12.0f;
    bool InvertX = false;
    bool InvertY = false;
    // 注視点は Arm の支点と独立したワールド座標オフセット。
    DirectX::SimpleMath::Vector3 LookAtOffset{0.0f, 1.0f, 0.0f};
};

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

// ===== 光源 =====
struct AreaLightingSettings
{
    DirectionalLightSettings Directional{};
    ToonSettings Toon{};
};
