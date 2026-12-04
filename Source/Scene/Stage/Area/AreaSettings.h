#pragma once

#include <optional>
#include <vector>
#include <SimpleMath.h>
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"
#include "Graphics/Settings/LightingSettings.h"
#include "Object/Character/AreaMovementSettings.h"

// ステージの Area が切り替える移動・光源設定。移動の型は Object/Character/AreaMovementSettings.h、カメラプロファイルは AreaCameraSettings.h に置く。

// ===== 光源 =====
// 光源・Toon と、霧の上書き。霧が空の profile は関卡の霧を使う（SceneDefinition::GetResolvedLighting）。
struct AreaLightingSettings
{
    DirectionalLightSettings Directional{};
    ToonSettings Toon{};
    std::optional<DistanceFogSettings> DistanceFog;
    std::optional<DustVeilSettings> DustVeil;
};
