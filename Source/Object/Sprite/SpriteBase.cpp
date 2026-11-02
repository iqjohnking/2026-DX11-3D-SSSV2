#include "Object/Sprite/SpriteBase.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

bool SpriteBase::Initialize(const std::string& texturePath, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const Texture> texture = resources->LoadTexture(texturePath, error);
    return texture && Initialize(texture, error);
}

bool SpriteBase::Initialize(const std::shared_ptr<const Texture>& texture, std::string& error, const std::string& pixelShaderPath)
{
    error.clear();
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    if (!device || !texture || !texture->IsLoaded())
    {
        error = "Renderer and sprite texture must be ready.";
        return false;
    }
    const std::string shaderPath = pixelShaderPath.empty() ? GetDefaultPixelShaderPath() : pixelShaderPath;
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const Shader> shader = resources->LoadShader(
        "shader/SpriteVS.cso",
        shaderPath,
        error);
    if (!shader)
    {
        return false;
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(Vertex3D) * 4;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
    if (FAILED(device->CreateBuffer(&desc, nullptr, vertices.GetAddressOf())))
    {
        error = "Failed to create sprite vertex buffer.";
        return false;
    }
    // 全て作成できてから置き換え、再初期化失敗時は以前の資源を残す。
    m_Texture = texture;
    m_Shader = std::move(shader);
    m_VertexBuffer = std::move(vertices);
    return true;
}

bool SpriteBase::SetSize(const Vector2& size)
{
    if (!std::isfinite(size.x) || !std::isfinite(size.y) || size.x <= 0.0f || size.y <= 0.0f)
    {
        return false;
    }
    m_Size = size;
    return true;
}

bool SpriteBase::SetUV(const Vector2& position, const Vector2& size)
{
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(size.x) || !std::isfinite(size.y) ||
        position.x < 0.0f || position.y < 0.0f || size.x <= 0.0f || size.y <= 0.0f ||
        position.x + size.x > 1.0f || position.y + size.y > 1.0f)
    {
        return false;
    }
    m_UvPosition = position;
    m_UvSize = size;
    return true;
}

bool SpriteBase::SetFramePaddingPixels(int pixels)
{
    if (pixels < 0) return false;

    m_FramePaddingPixels = pixels;
    return true;
}

bool SpriteBase::SetPivot(const Vector2& pivot)
{
    if (!std::isfinite(pivot.x) || !std::isfinite(pivot.y) ||
        pivot.x < 0.0f || pivot.x > 1.0f || pivot.y < 0.0f || pivot.y > 1.0f)
    {
        return false;
    }
    m_Pivot = pivot;
    return true;
}

bool SpriteBase::SetColor(const Color& color)
{
    if (!std::isfinite(color.x) || !std::isfinite(color.y) ||
        !std::isfinite(color.z) || !std::isfinite(color.w) ||
        color.x < 0.0f || color.x > 1.0f || color.y < 0.0f || color.y > 1.0f ||
        color.z < 0.0f || color.z > 1.0f || color.w < 0.0f || color.w > 1.0f)
    {
        return false;
    }
    m_Color = color;
    return true;
}

void SpriteBase::Update(float deltaTime)
{
    m_Animation2D.Update(deltaTime);
}

void SpriteBase::DrawQuad(const Matrix& world)
{
    if (!IsActive() || !m_IsVisible || !m_Texture || !m_Texture->IsLoaded() ||
        !m_Shader || !m_VertexBuffer)
    {
        return;
    }
    std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context)
    {
        return;
    }
    const Vector2 framePosition = m_Animation2D.GetUvPosition();
    const Vector2 frameSize = m_Animation2D.GetUvSize();
    const Vector2 frameUvSize = m_UvSize * frameSize;
    // 留め白が大きくても、コマの UV をゼロや負の幅にしない。
    const Vector2 padding{std::min(static_cast<float>(m_FramePaddingPixels) / m_Texture->GetWidth(), frameUvSize.x * 0.499f),
        std::min(static_cast<float>(m_FramePaddingPixels) / m_Texture->GetHeight(), frameUvSize.y * 0.499f)};
    const Vector2 uvPosition = m_UvPosition + m_UvSize * framePosition + padding;
    const Vector2 uvSize = frameUvSize - padding * 2.0f;
    if (uvSize.x <= 0.0f || uvSize.y <= 0.0f) return;

    constexpr Vector2 corners[] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f}};
    for (size_t i = 0; i < m_Vertices.size(); ++i)
    {
        Vertex3D& vertex = m_Vertices[i];
        vertex.Position = {(corners[i].x - m_Pivot.x) * m_Size.x,
                           (corners[i].y - m_Pivot.y) * m_Size.y, 0.0f};
        vertex.Color = m_Color;
        vertex.Uv = {uvPosition.x + (m_IsFlippedX ? 1.0f - corners[i].x : corners[i].x) * uvSize.x,
                     uvPosition.y + (m_IsFlippedY ? 1.0f - corners[i].y : corners[i].y) * uvSize.y};
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_VertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        return;
    }
    std::memcpy(mapped.pData, m_Vertices.data(), sizeof(m_Vertices));
    context->Unmap(m_VertexBuffer.Get(), 0);
    renderer->SetWorldMatrix(world);
    m_Shader->SetGpu();
    m_Texture->SetGpu(ShaderSlots::DiffuseTexture);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11Buffer* buffer = m_VertexBuffer.Get();
    constexpr UINT kStride = sizeof(Vertex3D), kOffset = 0;
    context->IASetVertexBuffers(0, 1, &buffer, &kStride, &kOffset);
    // 四頂点を直接描画するため、インデックスバッファは不要。
    context->Draw(4, 0);
}
