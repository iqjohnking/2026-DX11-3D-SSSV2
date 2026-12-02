#pragma once

#include <vector>
#include <SimpleMath.h>
#include "Scene/SceneLightingSettings.h"

// ステージの Area が切り替える移動・光源設定。カメラプロファイルは AreaCameraSettings.h に置く。

// ===== 移動 =====
enum class AreaMovementMode { Free3D, SideAxis, TopDown2D, Rail };

struct AreaMovementSettings
{
    AreaMovementMode Mode = AreaMovementMode::Free3D;
    DirectX::SimpleMath::Vector3 MoveAxis{1.0f, 0.0f, 0.0f};
    bool IsSideAxisHorizontalInputEnabled = false;
    DirectX::SimpleMath::Vector3 RailPoint{};
    DirectX::SimpleMath::Vector3 RailAxis{1.0f, 0.0f, 0.0f};
    std::vector<DirectX::SimpleMath::Vector3> RailPathPoints;
    bool IsRailAlignmentEnabled = false;
    float RailAlignSpeed = 4.0f;
    float DirectionHoldSeconds = 3.0f;
    float DirectionHoldBreakAngleDegrees = 15.0f;
    bool operator==(const AreaMovementSettings&) const = default;
};

// ===== 光源 =====
struct AreaLightingSettings
{
    DirectionalLightSettings Directional{};
    ToonSettings Toon{};
};
