#pragma once

#include <string>
#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"
#include "Graphics/Settings/RenderingSettingsData.h"
#include "Graphics/Material/ObjectOutlineSettings.h"

class ShadowMapPass;
class PostProcessPipeline;

// assets/settings/rendering.json の陰影・後処理・外輪郭と Lucian 描画効果を読み込む。Debug では保存も行う。
namespace RenderingSettingsLoader
{
    constexpr const char* kPath = "assets/settings/rendering.json";

    bool Load(RenderingSettingsData& outData, std::string& message, ObjectOutlineSettings* outOutlines = nullptr);
#if defined(_DEBUG)
    bool Save(const ShadowMapPass& shadowPass, const PostProcessPipeline& postProcess, const ObjectOutlineSettings& outlines,
        std::string& message);
    bool SaveLucianSettings(const LucianRenderingSettings& settings, std::string& message);
#endif
    bool LoadLucianSettings(LucianRenderingSettings& settings, std::string& message);
    // 種類ごとの外輪郭。defaults に各種類の差分を重ねた値を返す。
    bool LoadOutlineSettings(ObjectOutlineSettings& settings, std::string& message);
}
