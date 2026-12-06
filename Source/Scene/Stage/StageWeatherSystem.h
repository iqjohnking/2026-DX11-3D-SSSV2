#pragma once

#include <atomic>
#include <map>
#include "Graphics/Particles/ParticleEffect.h"
#include "Scene/Stage/StageWeather.h"

struct SceneDefinition;

// 現在の場面で使う天気を用意し、選ばれた一つだけを主役の周囲で再生する。
class StageWeatherSystem final
{
public:
    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    bool PrepareEffects(const SceneDefinition& definition, std::string& error);
    void SetWeather(StageWeather weather);
    void Update(const DirectX::SimpleMath::Vector3& playerPosition, bool isSandEmissionEnabled);
    bool IsSandActive() const { return m_Weather == StageWeather::Sand; }

private:
    StageWeather m_Weather = StageWeather::None;
    std::map<StageWeather, ParticleEffect> m_Effects;
};
