#pragma once

#include <optional>
#include <vector>
#include <SimpleMath.h>
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"
#include "Graphics/Settings/LightingSettings.h"
#include "Object/Character/AreaMovementSettings.h"

// ステージの Area が切り替える移動・光源設定。移動の型は Object/Character/AreaMovementSettings.h、カメラプロファイルは AreaCameraSettings.h に置く。

// ===== 光源 =====
/// 光源と Toon の設定、距離霧と砂の薄幕の上書き。未指定の効果は SceneDefinition::GetResolvedLighting でステージ既定値を補う。
struct AreaLightingSettings
{
    DirectionalLightSettings Directional{};
    ToonSettings Toon{};
    std::optional<DistanceFogSettings> DistanceFog;
    std::optional<DustVeilSettings> DustVeil;
};
