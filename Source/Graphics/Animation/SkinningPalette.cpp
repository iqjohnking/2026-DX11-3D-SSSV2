#include "Graphics/Animation/SkinningPalette.h"

#include "Graphics/Animation/SkinningConstants.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ShaderSlots.h"

namespace
{
constexpr std::size_t kPaletteBytes = sizeof(DirectX::SimpleMath::Matrix) * SkinningConstants::kMaxBones;
static_assert(sizeof(DirectX::SimpleMath::Matrix) == sizeof(float) * 16, "HLSL float4x4 layout must match.");
static_assert(kPaletteBytes % 16 == 0, "Constant buffers require 16-byte alignment.");
static_assert(kPaletteBytes <= D3D11_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 16, "Bone palette exceeds DX11 buffer capacity.");
}

bool SkinningPalette::Initialize(std::string& error)
{
    error.clear();
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(kPaletteBytes);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (!device || FAILED(device->CreateBuffer(&desc, nullptr, m_Buffer.ReleaseAndGetAddressOf())))
    {
        error = "Failed to create skinning constant buffer.";
        return false;
    }
    return true;
}

void SkinningPalette::Bind(const std::vector<DirectX::SimpleMath::Matrix>& matrices) const
{
    ID3D11DeviceContext* context = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        context = renderer->GetContext();
    }
    if (!context || !m_Buffer || matrices.size() != SkinningConstants::kMaxBones) return;

    context->UpdateSubresource(m_Buffer.Get(), 0, nullptr, matrices.data(), 0, 0);
    ID3D11Buffer* buffer = m_Buffer.Get();
    context->VSSetConstantBuffers(ShaderSlots::Bones, 1, &buffer);
}
