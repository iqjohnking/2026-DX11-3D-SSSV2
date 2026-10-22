#pragma once

#include <string>
#include "LucianRenderingSettings.h"
#include "ObjectOutlineSettings.h"

class ShadowMapPass;
class ToneMappingPass;
class Renderer;
class LucianCharacter;

// assets/settings/rendering.json の陰影・Tone Mapping・外輪郭と Lucian 描画効果を読み込み、実体へ適用する。Debug では保存も行う。
namespace RenderingSettingsLoader
{
    constexpr const char* kPath = "assets/settings/rendering.json";

    bool Load(ShadowMapPass& shadowPass, ToneMappingPass& toneMappingPass, Renderer& renderer, std::string& message);
#if defined(_DEBUG)
    bool Save(const ShadowMapPass& shadowPass, const ToneMappingPass& toneMappingPass, std::string& message);
#endif
    void ApplyLucianSettings(const LucianRenderingSettings& settings, LucianCharacter& lucian);
#if defined(_DEBUG)
    bool SaveLucianSettings(const LucianRenderingSettings& settings, std::string& message);
#endif
    bool LoadLucianSettings(LucianRenderingSettings& settings, std::string& message);
    bool LoadLucianSettings(LucianCharacter& lucian, std::string& message);
    // 種類ごとの外輪郭。defaults に各種類の差分を重ねた値を返す。
    bool LoadOutlineSettings(ObjectOutlineSettings& settings, std::string& message);
#if defined(_DEBUG)
    // defaults との差分だけを各種類へ書き戻す。defaults 自体は変更しない。
    bool SaveOutlineSettings(const ObjectOutlineSettings& settings, std::string& message);
#endif
}
