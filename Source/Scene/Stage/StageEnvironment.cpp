#include "Scene/Stage/StageEnvironment.h"

#include <algorithm>
#include <vector>
#include <d3d11.h>
#include "Graphics/Material/Texture.h"
#include "Resource/ResourceManager.h"
#include "Scene/Definition/SceneDefinition.h"

// ===== 準備 =====

bool StageEnvironment::Initialize(const SceneDefinition& definition, std::string& error)
{
    if (!m_Weather.PrepareEffects(definition, error)) return false;

    const std::string& skyboxPath = definition.SkyboxTexture;
    if (skyboxPath.empty()) return true;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const std::shared_ptr<const Texture> texture = resources->LoadTexture(skyboxPath, error);
    if (!texture) return false;

    ID3D11ShaderResourceView* view = texture->GetShaderResourceView();
    if (!view)
    {
        error = "skyboxTexture has no shader resource view: " + skyboxPath;
        return false;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    view->GetDesc(&desc);
    if (desc.ViewDimension != D3D11_SRV_DIMENSION_TEXTURECUBE)
    {
        error = "skyboxTexture must be a cubemap: " + skyboxPath;
        return false;
    }
    m_SkyboxTexture = texture;
    return true;
}

#if defined(_DEBUG)
bool StageEnvironment::PrepareWeatherChanges(const SceneDefinition& current, const SceneDefinition& definition, std::string& error)
{
    // 風素材を変えた編集稿は ApplyChanges が拒否するので、発射元にも取り込まない。
    if (definition.Wind != current.Wind) return true;
    return m_Weather.PrepareEffects(definition, error);
}
#endif

// ===== 描画へ渡す値 =====

std::optional<DirectX::SimpleMath::Color> StageEnvironment::GetBackgroundColor(const SceneDefinition& definition)
{
    return definition.BackgroundColor;
}

const Texture* StageEnvironment::GetSkyboxTexture(const SceneDefinition& definition) const
{
    if (!definition.VisualEffects.IsSkyboxEnabled) return nullptr;
    return m_SkyboxTexture.get();
}

std::optional<DistanceFogSettings> StageEnvironment::GetDistanceFog(const SceneDefinition& definition, const AreaLightingSettings& lighting) const
{
    if (!definition.VisualEffects.IsDistanceFogEnabled) return std::nullopt;

    // 関卡の霧か Area の上書きを、漸変の途中も含めて使う。
    std::optional<DistanceFogSettings> fog = lighting.DistanceFog;
    if (fog)
    {
        m_Weather.ApplyFogDust(*fog, definition.VisualEffects.IsFogDustEnabled);
    }
    return fog;
}

std::optional<DustVeilSettings> StageEnvironment::GetDustVeil(const SceneDefinition& definition, const AreaLightingSettings& lighting) const
{
    return m_Weather.GetDustVeil(lighting.DustVeil, definition.VisualEffects.IsDustVeilEnabled);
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
