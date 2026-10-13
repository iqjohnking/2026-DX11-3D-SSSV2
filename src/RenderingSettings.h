#pragma once

#include <string>
class ShadowMapPass;
class Renderer;
class SceneBase;

// ファイル操作だけを担当し、設定の実行中コピーは保持しない。
namespace RenderingSettings
{
    bool Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message);
    bool Save(const ShadowMapPass& shadowPass, std::string& message);
    bool LoadSceneSettings(SceneBase& scene, std::string& message);
    bool SaveSceneSettings(const SceneBase& scene, std::string& message);
    void ResetSceneSettings(SceneBase& scene);
}
