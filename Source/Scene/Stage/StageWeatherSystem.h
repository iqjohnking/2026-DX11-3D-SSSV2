#pragma once

#include <atomic>
#include <map>
#include <optional>
#include "Graphics/Passes/PostProcess/FogSettings.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Scene/Stage/StageWeather.h"

struct SceneDefinition;
struct StageWindSettings;

/// 現在の天気に合わせて、粒子と砂塵の流れを更新する。
class StageWeatherSystem final
{
public:
    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    bool PrepareEffects(const SceneDefinition& definition, std::string& error);
    /// 砂塵の濃さは fadeSeconds 秒で移り、出ている粒子は寿命まで残る。0 以下は即時で、粒子も消す。
    void SetWeather(StageWeather weather, const StageWindSettings& wind, float fadeSeconds);
    /// プレイヤーのワールド位置をもとに、現在の天気の発生位置を更新する。
    void UpdateParticles(const DirectX::SimpleMath::Vector3& playerPosition, bool isSandEmissionEnabled);
    /// 砂塵の濃さと流れを進める。
    void UpdateDust(const FogSettings& fog, float deltaTime);
    StageWeather GetWeather() const { return m_Weather; }
    bool IsSandActive() const { return m_Weather == StageWeather::Sand; }
    /// 砂塵の濃さへ掛ける 0〜1 の割合。砂の天気で 1、ほかの天気で 0、切り替え中はその間。
    float GetDustOpacity() const { return m_DustProgress * m_DustProgress * (3.0f - 2.0f * m_DustProgress); }
    const DirectX::SimpleMath::Vector2& GetWindDirection() const { return m_WindDirection; }
    float GetNoisePhase() const { return m_NoisePhase; }

private:
    StageWeather m_Weather = StageWeather::None;
    std::map<StageWeather, ParticleEffect> m_Effects;
    DirectX::SimpleMath::Vector2 m_WindDirection{1.0f, 0.0f};
    float m_DustNoiseSpeed = 0.0f;
    float m_NoisePhase = 0.0f;
    // 0 から 1 へ一定の速さで進める。
    float m_DustProgress = 0.0f;
    float m_DustFadeSeconds = 0.0f;
};
