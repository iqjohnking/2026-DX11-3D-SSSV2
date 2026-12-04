#pragma once

#include <vector>
#include <SimpleMath.h>

// 移動の方式（自由 3D・横軸・俯瞰・軌道）と、その方式の値。どの値を使うかはステージの Area が決め、
// CharacterMovementComponent が移動に適用する。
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
