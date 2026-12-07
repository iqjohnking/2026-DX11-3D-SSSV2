#pragma once

#include "Graphics/Passes/Shadow/ShadowSettings.h"
#include "Graphics/Passes/PostProcess/ToneMappingSettings.h"
#include "Graphics/Passes/PostProcess/PostProcessSettings.h"
#include "Graphics/Material/AlphaDitherParams.h"

/// rendering.json から読み込んだ全体描画設定。GPU 資源への適用は Game が行う。
struct RenderingSettingsData
{
    ShadowSettings Shadow;
    ToneMappingSettings ToneMapping;
    BloomSettings Bloom;
    ColorGradingSettings ColorGrading;
    FxaaSettings Fxaa;
    AlphaDitherParams DefaultAlphaDither;
};
