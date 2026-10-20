#pragma once

#include <string>
#include "SceneLightingSettings.h"

class ShadowMapPass;
class Renderer;
class LucianCharacter;

// Lucian の描画効果。調整値は assets/settings/rendering.json に置き、ここは中性値だけを持つ。
struct LucianRenderingSettings
{
    bool FaceSDFEnabled = false;
    AlphaDitherParams AlphaDither{};
};

// assets/settings/rendering.json の陰影と Lucian 描画効果を読み込み、実体へ適用する。Debug では保存も行う。
namespace RenderingSettings
{
    constexpr const char* kPath = "assets/settings/rendering.json";

    bool Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message);
#if defined(_DEBUG)
    bool Save(const ShadowMapPass& shadowPass, std::string& message);
#endif
    void ApplyLucianSettings(const LucianRenderingSettings& settings, LucianCharacter& lucian);
#if defined(_DEBUG)
    bool SaveLucianSettings(const LucianRenderingSettings& settings, std::string& message);
#endif
    bool LoadLucianSettings(LucianRenderingSettings& settings, std::string& message);
    bool LoadLucianSettings(LucianCharacter& lucian, std::string& message);
}
