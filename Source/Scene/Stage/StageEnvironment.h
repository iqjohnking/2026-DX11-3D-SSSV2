#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <SimpleMath.h>
#include "Graphics/Passes/PostProcess/FogSettings.h"
#include "Scene/Stage/Area/AreaSettings.h"
#include "Scene/Stage/StageWeatherSystem.h"

struct SceneDefinition;
class Texture;

/// 関卡の環境。描画が場面に問う関卡の見た目（背景色・空・距離霧・足跡）に答える。
/// 天気でだけ現れる効果（砂の模様・天気の粒子）は StageWeatherSystem に任せる。
/// 遊びの進行と配置は持たず、呼び出し側が配置と日夜の割合を渡す。GameScene とタイトルで共用する。
class StageEnvironment final
{
public:
    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
    {
        return StageWeatherSystem::PreloadResources(definition, cancelled, error);
    }
    static std::shared_ptr<const Texture> LoadSkybox(const std::string& skyboxPath, std::string& error);
    /// 空の cubemap と天気の発射元を用意する。
    bool Initialize(const SceneDefinition& definition, std::string& error);
#if defined(_DEBUG)
    /// 編集稿で使う天気の発射元を準備する。砂の素材の変更はステージの再読み込みが必要なため、ここでは準備を省く。
    bool PrepareWeatherChanges(const SceneDefinition& current, const SceneDefinition& definition, std::string& error);
#endif
    void BlendTo(const AreaEnvironmentSettings& profile, float seconds);
    void Update(float deltaTime);
    EnvironmentData GetRenderData(float night) const;
    StageWeather GetWeather() const { return m_Weather.GetWeather(); }
    /// 足跡は terrainBlend を持つ地面の shader だけが描く。
    static bool HasFootprintTerrain(const SceneDefinition& definition);
    /// 足跡の記録は続け、地形へ描くかだけを切り替える。
    static bool IsFootprintDrawingEnabled(const SceneDefinition& definition);
    /// 天気を fadeSeconds 秒かけて切り替える。0 以下は即時。
    void SetWeather(StageWeather weather, const StageWindSettings& wind, float fadeSeconds) { m_Weather.SetWeather(weather, wind, fadeSeconds); }
    /// 天気の粒子を focus（普通はプレイヤーの位置）の周りに出す。
    void UpdateParticles(const SceneDefinition& definition, const DirectX::SimpleMath::Vector3& focus);

private:
    AreaEnvironmentSettings m_From;
    AreaEnvironmentSettings m_Target;
    AreaEnvironmentSettings m_Current;
    float m_Elapsed = 0.0f;
    float m_Duration = 0.0f;
    float m_FromSkyOpacity = 0.0f;
    float m_SkyOpacity = 0.0f;
    StageWeatherSystem m_Weather;
    std::shared_ptr<const Texture> m_SkyboxTexture;
};
