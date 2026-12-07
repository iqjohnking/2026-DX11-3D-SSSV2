#pragma once

#include <atomic>
#include <map>
#include <optional>
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Scene/Stage/StageWeather.h"

struct AreaLightingSettings;
struct SceneDefinition;

/// 現在の天気に合わせて、粒子と砂塵の流れを更新する。
class StageWeatherSystem final
{
public:
    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    bool PrepareEffects(const SceneDefinition& definition, std::string& error);
    void SetWeather(StageWeather weather);
    /// プレイヤーのワールド位置をもとに、現在の天気の発生位置を更新する。
    void UpdateParticles(const DirectX::SimpleMath::Vector3& playerPosition, bool isSandEmissionEnabled);
    void UpdateDust(const AreaLightingSettings& lighting, float deltaTime);
    /// 距離霧へ現在の砂塵のずれを反映する。
    void ApplyFogDust(DistanceFogSettings& fog, bool isEnabled) const;
    std::optional<DustVeilSettings> GetDustVeil(std::optional<DustVeilSettings> veil, bool isEnabled) const;

private:
    bool IsSandActive() const { return m_Weather == StageWeather::Sand; }

    StageWeather m_Weather = StageWeather::None;
    std::map<StageWeather, ParticleEffect> m_Effects;
    std::optional<DirectX::SimpleMath::Vector2> m_WindDirection;
    DirectX::SimpleMath::Vector2 m_DustOffset{};
    float m_VeilTravel = 0.0f;
};
