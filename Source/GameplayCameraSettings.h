#pragma once

#include <SimpleMath.h>

// ロック中のカメラ移動と構図。調整値は所有キャラクターの JSON から受け取る。
struct CameraLockFramingSettings
{
    float NearLookDistance = 0.0f;
    float FarLookDistance = 0.0f;
    float ArmYawSpeed = 0.0f;
    float MinArmLength = 0.0f;
    float MaxArmLength = 0.0f;
    float ArmDistanceScale = 0.0f;
    float ArmLengthSpeed = 0.0f;
    float LockLookSpeed = 0.0f;
    float UnlockLookSpeed = 0.0f;
};

struct GameplayCameraControllerSettings
{
    float YawSpeedDegrees = 120.0f;
    float PitchSpeedDegrees = 90.0f;
    float MouseRadiansPerPixel = 0.005f;
    float MinPitchDegrees = -75.0f;
    float MaxPitchDegrees = 75.0f;
    float InitialPitchDegrees = 12.0f;
    bool IsXInverted = false;
    bool IsYInverted = false;
    // 注視点は Arm の支点と独立したワールド座標オフセット。
    DirectX::SimpleMath::Vector3 LookAtOffset{0.0f, 1.0f, 0.0f};
};
