#pragma once

#include <string>
#include "SceneLightingSettings.h"
class ShadowMapPass;
class Renderer;
class SceneBase;
class LucianCharacter;
enum class SceneName;

struct LucianRenderingSettings
{
    bool FaceSDFEnabled = true;
    AlphaDitherParams AlphaDither;
};

// 描画・Lucian 設定を読み込み、実体へ適用する。Debug では設定の保存も行う。
namespace RenderingSettings
{
    bool Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message);
#if defined(_DEBUG)
    bool Save(const ShadowMapPass& shadowPass, std::string& message);
#endif
    bool LoadSceneSettings(SceneBase& scene, std::string& message);
    LucianRenderingSettings DefaultLucianSettings();
    void ApplyLucianSettings(const LucianRenderingSettings& settings, LucianCharacter& lucian);
#if defined(_DEBUG)
    bool SaveLucianSettings(SceneName sceneName, const LucianRenderingSettings& settings, std::string& message);
#endif
    bool LoadLucianSettings(SceneName sceneName, LucianRenderingSettings& settings, std::string& message);
    bool LoadLucianSettings(SceneName sceneName, LucianCharacter& lucian, std::string& message);
}
