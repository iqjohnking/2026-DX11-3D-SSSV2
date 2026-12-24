#include "Scene/Stage/StageWeatherSystem.h"

#include <algorithm>
#include <cmath>
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Scene/Definition/SceneDefinition.h"

namespace
{
    // 未使用の天気は読み込まない。同じ天気を指定する区画が複数あっても発射元は共有する。
    bool UsesWeather(const SceneDefinition& definition, StageWeather weather)
    {
        if (weather == StageWeather::None) return false;
        if (weather == definition.DefaultWeather) return true;
        return std::any_of(definition.StageAreas.begin(), definition.StageAreas.end(),
            [weather](const StageAreaDefinition& area) { return area.Weather == weather; });
    }

    std::string GetPreset(const StageWeatherType& type, const SceneDefinition& definition)
    {
        if (type.Type == StageWeather::Sand && !definition.Wind.Effect.empty()) return definition.Wind.Effect;
        return type.ParticlePreset;
    }
}

// ===== 準備 =====

bool StageWeatherSystem::PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    for (const StageWeatherType& type : kStageWeatherTypes)
    {
        if (!UsesWeather(definition, type.Type)) continue;
        const std::string preset = GetPreset(type, definition);
        if (!ParticleEffectLoader::Preload(preset, cancelled, error))
        {
            error = "Stage weather " + preset + ": " + error;
            return false;
        }
    }
    return !cancelled.load();
}

bool StageWeatherSystem::PrepareEffects(const SceneDefinition& definition, std::string& error)
{
    for (const StageWeatherType& type : kStageWeatherTypes)
    {
        if (m_Effects.contains(type.Type) || !UsesWeather(definition, type.Type)) continue;
        const std::string preset = GetPreset(type, definition);
        ParticleEffectData data;
        if (!ParticleEffectLoader::Load(preset, data, error))
        {
            error = "Stage weather " + preset + ": " + error;
            return false;
        }
        if (!data.IsLooping)
        {
            error = "Stage weather " + preset + " requires a looping particle effect.";
            return false;
        }
        const auto entry = m_Effects.try_emplace(type.Type).first;
        ParticleEffect& effect = entry->second;
        if (!effect.Initialize(data, error))
        {
            m_Effects.erase(entry);
            error = "Stage weather " + preset + ": " + error;
            return false;
        }
    }
    return true;
}

// ===== 毎フレーム =====

void StageWeatherSystem::SetWeather(StageWeather weather, const StageWindSettings& wind, float fadeSeconds)
{
    const bool isImmediate = !std::isfinite(fadeSeconds) || fadeSeconds <= 0.0f;
    if (weather != m_Weather && m_Weather != StageWeather::None)
    {
        ParticleEffect& previous = m_Effects.at(m_Weather);
        previous.Stop();
        if (isImmediate)
        {
            previous.ClearParticles();
        }
    }
    m_Weather = weather;
    m_DustFadeSeconds = isImmediate ? 0.0f : fadeSeconds;
    if (isImmediate)
    {
        m_DustProgress = IsSandActive() ? 1.0f : 0.0f;
    }

    // 同じ天気でも F3 で風だけを変えたときは、新しく出す粒子に反映する。
    const float radians = DirectX::XMConvertToRadians(wind.DirectionDegrees);
    m_WindDirection = DirectX::SimpleMath::Vector2(std::cos(radians), std::sin(radians));
    m_DustNoiseSpeed = wind.Speed * wind.DustNoiseInfluence;

    float influence = 0.0f;
    switch (weather)
    {
    case StageWeather::None: return;
    case StageWeather::Sand: influence = wind.SandInfluence; break;
    case StageWeather::Rain: influence = wind.RainInfluence; break;
    case StageWeather::Snow: influence = wind.SnowInfluence; break;
    }

    // 落下速度とランダムなばらつきは粒子側に残し、風下への初速だけを加える。
    const DirectX::SimpleMath::Vector3 direction(m_WindDirection.x, 0.0f, m_WindDirection.y);
    ParticleEffect& effect = m_Effects.at(weather);
    effect.SetDirection(direction);
    effect.SetVelocity(direction * (wind.Speed * influence));
}

void StageWeatherSystem::UpdateParticles(const DirectX::SimpleMath::Vector3& playerPosition, bool isSandEmissionEnabled)
{
    if (m_Weather == StageWeather::None) return;
    ParticleEffect& effect = m_Effects.at(m_Weather);
    if (IsSandActive() && !isSandEmissionEnabled)
    {
        if (effect.IsEmissionEnabled())
        {
            effect.Stop();
            effect.ClearParticles();
        }
        return;
    }
    if (effect.IsEmissionEnabled())
    {
        effect.SetPosition(playerPosition);
    }
    else
    {
        effect.Play(playerPosition);
    }
}

void StageWeatherSystem::UpdateDust(const FogSettings& fog, float deltaTime)
{
    if (m_DustFadeSeconds > 0.0f && std::isfinite(deltaTime) && deltaTime > 0.0f)
    {
        const float step = deltaTime / m_DustFadeSeconds;
        const float target = IsSandActive() ? 1.0f : 0.0f;
        m_DustProgress += std::clamp(target - m_DustProgress, -step, step);
    }
    // 砂の天気から移った後も、消え切るまでは流し続ける。
    if (m_DustProgress <= 0.0f) return;

    // 格子単位で巻き戻し、Area の切り替えで縮尺が変わっても位相を保つ。
    if (fog.DustNoise)
    {
        const auto& noise = *fog.DustNoise;
        m_NoisePhase = std::fmod(m_NoisePhase + m_DustNoiseSpeed * noise.Scale * deltaTime, FogData::kNoisePeriod);
    }
}
