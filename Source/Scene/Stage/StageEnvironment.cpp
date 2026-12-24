#include "Scene/Stage/StageEnvironment.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include <d3d11.h>
#include "Graphics/Material/Texture.h"
#include "Graphics/Device/Renderer.h"
#include "Resource/ResourceManager.h"
#include "Scene/Definition/SceneDefinition.h"

using DirectX::SimpleMath::Vector3;
using DirectX::SimpleMath::Color;

namespace
{
    float LerpFloat(float from, float to, float t)
    {
        return from + (to - from) * t;
    }

    std::optional<DistanceFogSettings> LerpFog(
        const std::optional<DistanceFogSettings>& from, const std::optional<DistanceFogSettings>& to, float t)
    {
        if (!from && !to) return std::nullopt;

        DistanceFogSettings a = from ? *from : *to;
        DistanceFogSettings b = to ? *to : *from;
        if (!from)
        {
            a.Strength = 0.0f;
        }
        if (!to)
        {
            b.Strength = 0.0f;
        }
        DistanceFogSettings result = a;
        result.Start = LerpFloat(a.Start, b.Start, t);
        result.End = LerpFloat(a.End, b.End, t);
        result.Strength = LerpFloat(a.Strength, b.Strength, t);
        return result;
    }

    std::optional<HeightFogSettings> LerpHeightFog(
        const std::optional<HeightFogSettings>& from, const std::optional<HeightFogSettings>& to, float t)
    {
        if (!from && !to) return std::nullopt;

        HeightFogSettings a = from ? *from : *to;
        HeightFogSettings b = to ? *to : *from;
        if (!from)
        {
            a.Density = 0.0f;
        }
        if (!to)
        {
            b.Density = 0.0f;
        }
        HeightFogSettings result = a;
        result.Color = Vector3::Lerp(a.Color, b.Color, t);
        result.Density = LerpFloat(a.Density, b.Density, t);
        result.HeightFalloff = LerpFloat(a.HeightFalloff, b.HeightFalloff, t);
        result.StartDistance = LerpFloat(a.StartDistance, b.StartDistance, t);
        result.MaxOpacity = LerpFloat(a.MaxOpacity, b.MaxOpacity, t);
        result.SkyDistance = LerpFloat(a.SkyDistance, b.SkyDistance, t);
        return result;
    }

    std::optional<DustNoiseSettings> LerpDustNoise(
        const std::optional<DustNoiseSettings>& from, const std::optional<DustNoiseSettings>& to, float t)
    {
        if (!from && !to) return std::nullopt;

        const DustNoiseSettings& a = from ? *from : *to;
        const DustNoiseSettings& b = to ? *to : *from;
        DustNoiseSettings result;
        result.Color = Vector3::Lerp(a.Color, b.Color, t);
        result.Strength = LerpFloat(from ? a.Strength : 0.0f, to ? b.Strength : 0.0f, t);
        result.StartDistance = LerpFloat(a.StartDistance, b.StartDistance, t);
        result.Scale = LerpFloat(a.Scale, b.Scale, t);
        result.Stretch = LerpFloat(a.Stretch, b.Stretch, t);
        return result;
    }
}

// ===== 準備 =====

bool StageEnvironment::Initialize(const SceneDefinition& definition, std::string& error)
{
    if (!m_Weather.PrepareEffects(definition, error)) return false;

    if (definition.SkyboxTexture.empty()) return true;
    m_SkyboxTexture = LoadSkybox(definition.SkyboxTexture, error);
    return m_SkyboxTexture != nullptr;
}

std::shared_ptr<const Texture> StageEnvironment::LoadSkybox(const std::string& skyboxPath, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return nullptr;
    }
    const std::shared_ptr<const Texture> texture = resources->LoadTexture(skyboxPath, error);
    if (!texture) return nullptr;

    ID3D11ShaderResourceView* view = texture->GetShaderResourceView();
    if (!view)
    {
        error = "skyboxTexture has no shader resource view: " + skyboxPath;
        return nullptr;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    view->GetDesc(&desc);
    if (desc.ViewDimension != D3D11_SRV_DIMENSION_TEXTURECUBE)
    {
        error = "skyboxTexture must be a cubemap: " + skyboxPath;
        return nullptr;
    }
    return texture;
}

#if defined(_DEBUG)
bool StageEnvironment::PrepareWeatherChanges(const SceneDefinition& current, const SceneDefinition& definition, std::string& error)
{
    // 砂の素材の変更は ApplyChanges が拒否するため、ここでも反映しない。
    if (definition.Wind.Effect != current.Wind.Effect) return true;
    return m_Weather.PrepareEffects(definition, error);
}
#endif

// ===== 環境の切り替え =====

void StageEnvironment::BlendTo(const AreaEnvironmentSettings& profile, float seconds)
{
    // 無効な効果は濃さ 0 から補間し、編集用の値は残す。
    AreaEnvironmentSettings target = profile;
    // 背景色のないステージでも、設定のある区画へ滑らかに移れるようにする。
    if (!target.BackgroundColor)
    {
        const float* rgb = Renderer::kBackgroundColor;
        target.BackgroundColor = ColorSpace::SrgbToLinear({rgb[0], rgb[1], rgb[2], rgb[3]});
    }
    if (!target.IsDistanceFogEnabled)
    {
        target.Fog.Distance.reset();
    }
    if (!target.IsHeightFogEnabled)
    {
        target.Fog.HeightFog.reset();
    }
    if (!target.IsDustNoiseEnabled)
    {
        target.Fog.DustNoise.reset();
    }
    if (seconds > 0.0f && target == m_Target) return;

    m_Target = target;
    m_Elapsed = 0.0f;
    m_Duration = seconds;
    if (!m_Current.BackgroundColor || !std::isfinite(seconds) || seconds <= 0.0f)
    {
        m_Duration = 0.0f;
        m_Current = target;
        m_SkyOpacity = target.IsSkyboxEnabled ? 1.0f : 0.0f;
        return;
    }
    m_From = m_Current;
    m_FromSkyOpacity = m_SkyOpacity;
}

void StageEnvironment::Update(float deltaTime)
{
    m_Weather.UpdateDust(m_Current.Fog, deltaTime);
    if (m_Duration <= 0.0f || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    m_Elapsed = std::min(m_Duration, m_Elapsed + deltaTime);
    const float progress = m_Elapsed / m_Duration;
    const float t = progress * progress * (3.0f - 2.0f * progress);
    m_SkyOpacity = LerpFloat(m_FromSkyOpacity, m_Target.IsSkyboxEnabled ? 1.0f : 0.0f, t);
    if (m_Elapsed >= m_Duration)
    {
        m_Current = m_Target;
        m_Duration = 0.0f;
        return;
    }

    m_Current.BackgroundColor = Color::Lerp(*m_From.BackgroundColor, *m_Target.BackgroundColor, t);
    m_Current.Fog.Distance = LerpFog(m_From.Fog.Distance, m_Target.Fog.Distance, t);
    m_Current.Fog.HeightFog = LerpHeightFog(m_From.Fog.HeightFog, m_Target.Fog.HeightFog, t);
    m_Current.Fog.DustNoise = LerpDustNoise(m_From.Fog.DustNoise, m_Target.Fog.DustNoise, t);
    m_Current.NightSurfaceSaturation = LerpFloat(m_From.NightSurfaceSaturation, m_Target.NightSurfaceSaturation, t);
    m_Current.NightSky = Vector3::Lerp(m_From.NightSky, m_Target.NightSky, t);
    m_Current.NightSkyBrightness = LerpFloat(m_From.NightSkyBrightness, m_Target.NightSkyBrightness, t);
    m_Current.NightFog = Vector3::Lerp(m_From.NightFog, m_Target.NightFog, t);
    m_Current.NightHeightFog = Vector3::Lerp(m_From.NightHeightFog, m_Target.NightHeightFog, t);
    m_Current.NightDust = Vector3::Lerp(m_From.NightDust, m_Target.NightDust, t);
    m_Current.NightSandTint = Vector3::Lerp(m_From.NightSandTint, m_Target.NightSandTint, t);
}

// ===== 描画へ渡す値 =====

EnvironmentData StageEnvironment::GetRenderData(float night) const
{
    EnvironmentData data;
    data.Sky.TextureMap = m_SkyboxTexture.get();
    data.Sky.Opacity = m_SkyOpacity;
    data.Sky.BackgroundColor = m_Current.BackgroundColor;
    data.Sky.Night = night;
    data.Sky.NightColor = m_Current.NightSky * m_Current.NightSkyBrightness;
    data.SurfaceSaturation = m_Current.NightSurfaceSaturation;
    data.SandTint = Vector3::Lerp(Vector3::One, m_Current.NightSandTint, night);
    FogData& fog = data.Fog;
    if (m_Current.Fog.Distance && m_Current.BackgroundColor)
    {
        fog.Distance = *m_Current.Fog.Distance;
        const Color& color = *m_Current.BackgroundColor;
        fog.BackgroundColor = Vector3::Lerp({color.x, color.y, color.z}, m_Current.NightFog, night);
    }
    if (m_Current.Fog.HeightFog)
    {
        fog.HeightFog = *m_Current.Fog.HeightFog;
        fog.HeightFog.Color = Vector3::Lerp(fog.HeightFog.Color, m_Current.NightHeightFog, night);
    }
    const float dustOpacity = m_Weather.GetDustOpacity();
    if (dustOpacity > 0.0f && m_Current.Fog.DustNoise)
    {
        fog.DustNoise = *m_Current.Fog.DustNoise;
        fog.DustNoise.Strength *= dustOpacity;
        fog.DustNoise.Color = Vector3::Lerp(fog.DustNoise.Color, m_Current.NightDust, night);
        fog.WindDirection = m_Weather.GetWindDirection();
        fog.NoisePhase = m_Weather.GetNoisePhase();
    }
    return data;
}

bool StageEnvironment::HasFootprintTerrain(const SceneDefinition& definition)
{
    const std::vector<SceneObjectDefinition>& objects = definition.Objects;
    return std::any_of(objects.begin(), objects.end(),
        [](const SceneObjectDefinition& object) { return object.IsActive && object.TerrainBlend.has_value(); });
}

bool StageEnvironment::IsFootprintDrawingEnabled(const SceneDefinition& definition)
{
    return definition.VisualEffects.IsFootprintsEnabled;
}

void StageEnvironment::UpdateParticles(const SceneDefinition& definition, const DirectX::SimpleMath::Vector3& focus)
{
    m_Weather.UpdateParticles(focus, definition.VisualEffects.IsWindParticlesEnabled);
}
