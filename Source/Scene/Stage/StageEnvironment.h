#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <SimpleMath.h>
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"
#include "Scene/Stage/StageWeatherSystem.h"

struct AreaLightingSettings;
struct SceneDefinition;
class Texture;

/// 関卡の環境。描画が場面に問う関卡の見た目（背景色・空・距離霧・足跡）に答える。
/// 天気でだけ現れる効果（砂塵・砂の薄幕・天気の粒子）は StageWeatherSystem に任せる。
/// 遊びの進行と配置は持たず、呼び出し側が今の配置と光源を渡す。GameScene とタイトルで共用する。
class StageEnvironment final
{
public:
    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
    {
        return StageWeatherSystem::PreloadResources(definition, cancelled, error);
    }
    /// 空の cubemap と天気の発射元を用意する。
    bool Initialize(const SceneDefinition& definition, std::string& error);
#if defined(_DEBUG)
    /// 編集稿で使う天気の発射元を準備する。風の変更はステージの再読み込みが必要なため、ここでは準備を省く。
    bool PrepareWeatherChanges(const SceneDefinition& current, const SceneDefinition& definition, std::string& error);
#endif
    /// 背景と距離霧の色。無ければ霧も描かれない。
    static std::optional<DirectX::SimpleMath::Color> GetBackgroundColor(const SceneDefinition& definition);
    const Texture* GetSkyboxTexture(const SceneDefinition& definition) const;
    /// 表示が無効なら空を返し、砂嵐中は風で流れた砂塵の位置を反映する。
    std::optional<DistanceFogSettings> GetDistanceFog(const SceneDefinition& definition, const AreaLightingSettings& lighting) const;
    std::optional<DustVeilSettings> GetDustVeil(const SceneDefinition& definition, const AreaLightingSettings& lighting) const;
    /// 足跡は terrainBlend を持つ地面の shader だけが描く。
    static bool HasFootprintTerrain(const SceneDefinition& definition);
    /// 足跡の記録は続け、地形へ描くかだけを切り替える。
    static bool IsFootprintDrawingEnabled(const SceneDefinition& definition);
    void SetWeather(StageWeather weather) { m_Weather.SetWeather(weather); }
    /// 天気の粒子を focus（普通はプレイヤーの位置）の周りに出す。
    void UpdateParticles(const SceneDefinition& definition, const DirectX::SimpleMath::Vector3& focus);
    void UpdateDust(const AreaLightingSettings& lighting, float deltaTime) { m_Weather.UpdateDust(lighting, deltaTime); }

private:
    StageWeatherSystem m_Weather;
    std::shared_ptr<const Texture> m_SkyboxTexture;
};
