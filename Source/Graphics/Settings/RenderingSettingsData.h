#pragma once

#include "Camera/GameplayCameraSettings.h"
#include "Graphics/Passes/Shadow/ShadowSettings.h"
#include "Graphics/Passes/PostProcess/ToneMappingSettings.h"
#include "Graphics/Passes/PostProcess/PostProcessSettings.h"
#include "Graphics/Material/AlphaDitherParams.h"

// rendering.json から読み込んだ全体描画設定。GPU 資源への適用は Game が行う。
struct RenderingSettingsData
{
    ShadowSettings Shadow;
    ToneMappingSettings ToneMapping;
    BloomSettings Bloom;
    ColorGradingSettings ColorGrading;
    FxaaSettings Fxaa;
    AlphaDitherParams DefaultAlphaDither;
    float CameraOcclusionOpacity = 1.0f;
    float CameraOcclusionFadeRatePerSecond = 0.0f;
    float CameraOcclusionRestoreRatePerSecond = 0.0f;
    CameraShakeSettings CameraShake{};
};
