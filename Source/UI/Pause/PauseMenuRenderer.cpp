#include "UI/Pause/PauseMenuRenderer.h"

#include <cstring>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/Texture.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

bool PauseMenuRenderer::Initialize(std::string& error)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer)
    {
        error = "Pause menu requires the renderer.";
        return false;
    }
    ID3D11Device* device = renderer->GetDevice();
    if (!device)
    {
        error = "Pause menu requires the renderer.";
        return false;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    m_Shader = resources->LoadShader("shader/SpriteVS.cso", "shader/SpritePS.cso", error);
    if (!m_Shader) return false;

    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->CreateWhite())
    {
        error = "Cannot create pause menu texture.";
        return false;
    }
    m_Texture = std::move(texture);
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(sizeof(Vertex3D) * kVertexCapacity);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&desc, nullptr, m_Buffer.GetAddressOf())))
    {
        error = "Cannot create pause menu vertices.";
        return false;
    }
    m_Vertices.reserve(kVertexCapacity);
    return true;
}
void PauseMenuRenderer::Begin() { m_Vertices.clear(); }
void PauseMenuRenderer::AddVertex(const Vector2& position, const Color& color)
{
    Vertex3D vertex{};
    vertex.Position = {position.x, position.y, 0.0f};
    // SpritePS が画面へ戻すため、作者の sRGB 色を一度リニアへ変換する。
    vertex.Color = ColorSpace::SrgbToLinear(color);
    m_Vertices.push_back(vertex);
}
void PauseMenuRenderer::AddQuad(const Vector2& a, const Vector2& b, const Vector2& c, const Vector2& d, const Color& color)
{
    if (m_Vertices.size() + 6 > kVertexCapacity) return;

    AddVertex(a, color); AddVertex(b, color); AddVertex(c, color);
    AddVertex(a, color); AddVertex(c, color); AddVertex(d, color);
}
void PauseMenuRenderer::AddRect(float left, float top, float width, float height, const Color& color)
{
    AddQuad({left, top}, {left + width, top}, {left + width, top + height}, {left, top + height}, color);
}
// 溜めた頂点を動的バッファへ書き込み、2D 用の描画状態で一度に描く。
// 深度は使わず、追加順(後に積んだものが手前)で重なる。
void PauseMenuRenderer::Draw(Renderer& renderer)
{
    ID3D11DeviceContext* context = renderer.GetContext();
    if (!context || !m_Buffer || !m_Shader || !m_Texture || m_Vertices.empty()) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_Buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;

    std::memcpy(mapped.pData, m_Vertices.data(), m_Vertices.size() * sizeof(Vertex3D));
    context->Unmap(m_Buffer.Get(), 0);
    renderer.SetProjection2D();
    renderer.SetWorldMatrix(Matrix::Identity);
    renderer.SetDepthMode(Renderer::DepthMode::Disabled);
    renderer.SetBlendMode(Renderer::BlendMode::Alpha);
    renderer.SetCullMode(D3D11_CULL_NONE);
    renderer.SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
    m_Shader->SetGpu();
    m_Texture->SetGpu();
    const UINT stride = sizeof(Vertex3D), offset = 0;
    ID3D11Buffer* buffer = m_Buffer.Get();
    context->IASetVertexBuffers(0, 1, &buffer, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(static_cast<UINT>(m_Vertices.size()), 0);
}
