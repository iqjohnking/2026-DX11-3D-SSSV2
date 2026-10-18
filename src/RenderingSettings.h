#pragma once

#include <string>
class ShadowMapPass;
class Renderer;
class SceneBase;
class LucianCharacter;
enum class SceneName;

// ファイル操作だけを担当し、設定の実行中コピーは保持しない。
namespace RenderingSettings
{
    bool Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message);
    bool Save(const ShadowMapPass& shadowPass, std::string& message);
    // lucian が nullptr の場合は場面設定だけを扱う。対象は呼び出し中だけ借用する。
    bool LoadSceneSettings(SceneBase& scene, std::string& message, LucianCharacter* lucian = nullptr);
    bool SaveSceneSettings(const SceneBase& scene, std::string& message, const LucianCharacter* lucian = nullptr);
    void ResetSceneSettings(SceneBase& scene, LucianCharacter* lucian = nullptr);
    // 場面の生成側が、初期化済みの Lucian 本人へ保存設定を適用する。
    bool LoadLucianSettings(SceneName sceneName, LucianCharacter& lucian, std::string& message);
}
