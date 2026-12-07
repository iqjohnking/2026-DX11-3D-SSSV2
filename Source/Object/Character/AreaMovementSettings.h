/// @file

#pragma once

#include <vector>
#include <SimpleMath.h>

/// Area が選ぶ移動方式。
enum class AreaMovementMode { Free3D, SideAxis, TopDown2D, Rail };

/// Area が選ぶ移動方式と、移動方向やレールの制約。
/// Area が選んだ方式とその設定値。CharacterMovementComponent が移動に適用する。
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
