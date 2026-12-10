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

/// 関卡ファイルの空・距離霧・砂塵・天気の粒子を描く側へ渡す。遊びの進行は持たず、GameScene とタイトルで共用する。
/// 配置は持たない。呼び出し側が今の配置と光源を渡す。
class StageScenery final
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
    const Texture* GetSkyboxTexture(const SceneDefinition& definition) const;
    /// 表示が無効なら空を返し、砂嵐中は風で流れた砂塵の位置を反映する。
    std::optional<DistanceFogSettings> GetDistanceFog(const SceneDefinition& definition, const AreaLightingSettings& lighting) const;
    std::optional<DustVeilSettings> GetDustVeil(const SceneDefinition& definition, const AreaLightingSettings& lighting) const;
    /// 足跡は terrainBlend を持つ地面の shader だけが描く。
    static bool HasFootprintTerrain(const SceneDefinition& definition);
    void SetWeather(StageWeather weather) { m_Weather.SetWeather(weather); }
    /// 天気の粒子を focus（普通はプレイヤーの位置）の周りに出す。
    void UpdateParticles(const SceneDefinition& definition, const DirectX::SimpleMath::Vector3& focus);
    void UpdateDust(const AreaLightingSettings& lighting, float deltaTime) { m_Weather.UpdateDust(lighting, deltaTime); }

private:
    StageWeatherSystem m_Weather;
    std::shared_ptr<const Texture> m_SkyboxTexture;
};
