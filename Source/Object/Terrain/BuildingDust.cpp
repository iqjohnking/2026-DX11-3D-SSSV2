#include "Object/Terrain/BuildingDust.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"
#include "Resource/ResourceManager.h"

bool BuildingDust::Initialize(std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!resources || !renderer || !renderer->GetDevice())
    {
        error = "Renderer or ResourceManager is unavailable.";
        return false;
    }
    m_SideTexture = resources->LoadTexture("assets/texture/terrain/dust_side.png", error);
    if (!m_SideTexture) return false;
    m_TopTexture = resources->LoadTexture("assets/texture/terrain/dust_top.png", error);
    if (!m_TopTexture) return false;

    const BuildingDustSettings settings;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(settings);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA initialData{};
    initialData.pSysMem = &settings;
    if (FAILED(renderer->GetDevice()->CreateBuffer(&desc, &initialData, m_Buffer.ReleaseAndGetAddressOf())))
    {
        error = "Failed to create building dust buffer.";
        return false;
    }
    return true;
}

void BuildingDust::SetSettings(const BuildingDustSettings& settings)
{
    if (!m_Buffer) return;
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer || !renderer->GetContext()) return;
    renderer->GetContext()->UpdateSubresource(m_Buffer.Get(), 0, nullptr, &settings, 0, 0);
}

void BuildingDust::Bind() const
{
    if (!m_Buffer) return;
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer || !renderer->GetContext()) return;
    m_SideTexture->SetGpu(ShaderSlots::kDustSideTexture);
    m_TopTexture->SetGpu(ShaderSlots::kDustTopTexture);
    ID3D11Buffer* buffer = m_Buffer.Get();
    renderer->GetContext()->PSSetConstantBuffers(ShaderSlots::kBuildingDust, 1, &buffer);
}
