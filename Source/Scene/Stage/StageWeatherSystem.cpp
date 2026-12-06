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
        if (type.Type == StageWeather::Sand && definition.Wind) return definition.Wind->Effect;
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
        if (definition.Wind)
        {
            const float radians = DirectX::XMConvertToRadians(definition.Wind->DirectionDegrees);
            effect.SetDirection({std::cos(radians), 0.0f, std::sin(radians)});
        }
    }
    return true;
}

// ===== 毎フレーム =====

void StageWeatherSystem::SetWeather(StageWeather weather)
{
    if (weather == m_Weather) return;
    if (m_Weather != StageWeather::None)
    {
        ParticleEffect& previous = m_Effects.at(m_Weather);
        previous.Stop();
        // 室内に入ったフレームに、屋外で出た雨や砂も片付ける。
        previous.ClearParticles();
    }
    m_Weather = weather;
}

void StageWeatherSystem::Update(const DirectX::SimpleMath::Vector3& playerPosition, bool isSandEmissionEnabled)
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
