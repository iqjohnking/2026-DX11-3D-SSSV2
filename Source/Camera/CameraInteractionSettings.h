#pragma once

#include <optional>

/// カメラとの関係と、物体ごとの距離フェードの上書き。値だけを持ち、描画用の換算は
/// Graphics/Material/AlphaDitherResolve.h が行う。
struct CameraInteractionSettings
{
    bool IsCollisionEnabled = false;
    bool IsOcclusionFadeEnabled = false;
    bool IsNearFadeEnabled = false;
    bool IsFarFadeEnabled = false;
    std::optional<float> NearFadeEnd;
    std::optional<float> NearFadeStart;
    std::optional<float> FarFadeStart;
    std::optional<float> FarFadeEnd;
    bool operator==(const CameraInteractionSettings& other) const = default;
};
