#include "Graphics/Bullets/BulletRenderer.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Model/ModelRenderer.h"
#include "Graphics/Model/StaticModel.h"
#include "Graphics/Model/SphereMesh.h"
#include "Graphics/Material/Texture.h"
#include "Object/Bullet/Bullet.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // shader/BulletOrb.hlsli の BulletStyle と同じ 112 バイト。
    struct BulletStyleConstants
    {
        Vector4 CoreColor;
        Vector4 RimColor;
        Vector4 NoiseColor;
        Vector4 HighlightColor;
        Vector4 HighlightDirection;
        float RimPower = 1.0f;
        float Opacity = 1.0f;
        float NoiseScale = 1.0f;
        float NoiseSpeed = 0.0f;
        float NoiseContrast = 1.0f;
        float HighlightPower = 1.0f;
        float Shading = 0.0f;
        float Padding = 0.0f;
    };
    static_assert(sizeof(BulletStyleConstants) == 112);
    static_assert(offsetof(BulletStyleConstants, HighlightDirection) == 64);
    static_assert(offsetof(BulletStyleConstants, RimPower) == 80);
    static_assert(offsetof(BulletStyleConstants, NoiseContrast) == 96);
    static_assert(sizeof(BulletStyleConstants) * kMaxBulletStyles <= D3D11_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 16);

    constexpr std::size_t kInitialCapacity = 64;
    // 四角形は二つの三角形で 6 頂点。
    constexpr UINT kVerticesPerBullet = 6;

    Vector4 ToVector4(const Vector3& value)
    {
        return Vector4(value.x, value.y, value.z, 0.0f);
    }
}

// ===== 初期化と終了 =====

// ===== 準備 =====

bool BulletRenderer::CreateSphere(BulletAppearance& appearance, const Vector3& diffuse, const Vector3& emission, std::string& error)
{
    // 全弾で共有し、発射時には GPU 資源を作らない。
    SphereMesh sphere;
    if (!sphere.Create(1.0f))
    {
        error = "Failed to create the bullet sphere.";
        return false;
    }
    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->CreateWhite())
    {
        error = "Failed to create the bullet texture.";
        return false;
    }
    ModelData source;
    ModelMeshData mesh;
    mesh.Name = "BulletSphere";
    mesh.Vertices = sphere.GetVertices();
    mesh.Indices = sphere.GetIndices();
    source.Meshes.push_back(std::move(mesh));
    ModelMaterialData material;
    material.Parameters.Diffuse = Color(diffuse.x, diffuse.y, diffuse.z, 1.0f);
    material.Parameters.Emission = Color(emission.x, emission.y, emission.z, 1.0f);
    source.Materials.push_back(material);
    std::shared_ptr<StaticModel> bulletModel = std::make_shared<StaticModel>();
    if (!bulletModel->Create(source, {texture}, error)) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const auto shader = resources->LoadShader("shader/SU_VS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error);
    if (!shader) return false;

    appearance.Model = std::move(bulletModel);
    appearance.ModelShader = shader;
    appearance.IsAvailable = true;
    return true;
}

bool BulletRenderer::Initialize(const std::vector<BulletStyleSettings>& styles, std::string& error)
{
    error.clear();
    if (styles.empty() || styles.size() > kMaxBulletStyles)
    {
        error = "Bullet style count is out of range.";
        return false;
    }
    std::array<BulletStyleConstants, kMaxBulletStyles> constants{};
    for (std::size_t i = 0; i < styles.size(); ++i)
    {
        const BulletStyleSettings& style = styles[i];
        BulletStyleConstants& target = constants[i];
        target.CoreColor = ToVector4(style.CoreColor);
        target.RimColor = ToVector4(style.RimColor);
        target.NoiseColor = ToVector4(style.NoiseColor);
        target.HighlightColor = ToVector4(style.HighlightColor);
        Vector3 direction = style.HighlightDirection;
        direction.Normalize();
        target.HighlightDirection = ToVector4(direction);
        target.RimPower = style.RimPower;
        target.Opacity = style.Opacity;
        target.NoiseScale = style.NoiseScale;
        target.NoiseSpeed = style.NoiseSpeed;
        target.NoiseContrast = style.NoiseContrast;
        target.HighlightPower = style.HighlightPower;
        target.Shading = style.Shading;
    }
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(sizeof(constants));
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = constants.data();
    Microsoft::WRL::ComPtr<ID3D11Buffer> styleBuffer;
    if (!device || FAILED(device->CreateBuffer(&desc, &initial, styleBuffer.GetAddressOf())))
    {
        error = "Failed to create the bullet style constant buffer.";
        return false;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const Shader> shader = resources->LoadShader(
        "shader/BulletOrbVS.cso", "shader/BulletOrbPS.cso", error);
    if (!shader) return false;

    Shutdown();
    m_StyleBuffer = std::move(styleBuffer);
    m_Shader = std::move(shader);
    if (!EnsureCapacity(kInitialCapacity))
    {
        error = "Failed to create the bullet instance buffer.";
        Shutdown();
        return false;
    }
    return true;
}

// ===== 毎フレーム =====

void BulletRenderer::DrawOpaque(std::span<const Bullet> bullets)
{
    for (const Bullet& bullet : bullets)
    {
        const BulletAppearance& appearance = *bullet.Type->Appearance;
        if (!appearance.Model || !appearance.ModelShader)
        {
            continue;
        }

        const Transform pose = bullet.Pose.GetWorldTransform();
        const Matrix world = Matrix::CreateScale(bullet.GetWorldRadius()) * pose.GetRotationMatrix() * Matrix::CreateTranslation(pose.GetPosition());
        const ModelDrawSettings settings = ModelRenderer::GetObjectDrawSettings(bullet.CameraInteraction, 1.0f);
        ModelAppearance material;
        material.Parameters.Tint = Vector4(bullet.Intensity, bullet.Intensity, bullet.Intensity, 1.0f);
        ModelRenderer::Draw(*appearance.Model, *appearance.ModelShader, world, material, settings);
    }
    DrawOrbs(bullets, BulletBlendMode::Opaque);
}

void BulletRenderer::DrawTranslucent(std::span<const Bullet> bullets)
{
    DrawOrbs(bullets, BulletBlendMode::IsAdditive);
    DrawOrbs(bullets, BulletBlendMode::Alpha);
}

void BulletRenderer::DrawOrbs(std::span<const Bullet> bullets, BulletBlendMode blendMode)
{
    m_Instances.clear();
    for (const Bullet& bullet : bullets)
    {
        const BulletAppearance& appearance = *bullet.Type->Appearance;
        if (!appearance.IsAvailable || appearance.Model || appearance.BlendMode != blendMode)
        {
            continue;
        }

        BulletInstanceData instance;
        instance.Position = bullet.Pose.GetWorldPosition();
        instance.Radius = bullet.GetWorldRadius();
        instance.StyleIndex = appearance.OrbStyleIndex;
        instance.Intensity = bullet.Intensity;
        instance.AnimationTime = bullet.AnimationTime;
        m_Instances.push_back(instance);
    }
    if (blendMode == BulletBlendMode::Alpha && m_Instances.size() > 1)
    {
        const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
        if (!renderer) return;

        const Vector3 camera = renderer->GetCameraPosition();
        std::sort(m_Instances.begin(), m_Instances.end(), [&camera](const BulletInstanceData& a, const BulletInstanceData& b)
        {
            return Vector3::DistanceSquared(a.Position, camera) > Vector3::DistanceSquared(b.Position, camera);
        });
    }
    Draw(m_Instances, blendMode);
}

void BulletRenderer::Draw(std::span<const BulletInstanceData> instances, BulletBlendMode blendMode)
{
    if (instances.empty() || !m_Shader || !m_StyleBuffer) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context || !EnsureCapacity(instances.size())) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_InstanceBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;

    std::memcpy(mapped.pData, instances.data(), instances.size_bytes());
    context->Unmap(m_InstanceBuffer.Get(), 0);

    // World は使わないが、現在の View と Projection を b0 へ送る。
    renderer->SetWorldMatrix(Matrix::Identity);
    renderer->SetCullMode(D3D11_CULL_NONE);
    // 不透明だけが深度を書く。半透明と加算は不透明な物に隠れるが、互いを隠さない。
    switch (blendMode)
    {
    case BulletBlendMode::Opaque:
        renderer->SetBlendMode(Renderer::BlendMode::Opaque);
        renderer->SetDepthMode(Renderer::DepthMode::ReadWrite);
        break;
    case BulletBlendMode::IsAdditive:
        renderer->SetBlendMode(Renderer::BlendMode::IsAdditive);
        renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
        break;
    case BulletBlendMode::Alpha:
        renderer->SetBlendMode(Renderer::BlendMode::Alpha);
        renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
        break;
    }
    m_Shader->SetGpu();
    // 頂点は SV_VertexID から作るため、入力レイアウトと頂点バッファは使わない。
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11ShaderResourceView* view = m_InstanceView.Get();
    context->VSSetShaderResources(ShaderSlots::kBulletInstances, 1, &view);
    ID3D11Buffer* styleBuffer = m_StyleBuffer.Get();
    context->PSSetConstantBuffers(ShaderSlots::kBulletStyles, 1, &styleBuffer);
    renderer->DrawInstanced(kVerticesPerBullet, static_cast<UINT>(instances.size()));
    // 他の描画が同じスロットを読まないよう、借りた SRV を外す。
    ID3D11ShaderResourceView* empty = nullptr;
    context->VSSetShaderResources(ShaderSlots::kBulletInstances, 1, &empty);
}

// ===== 終了 =====

void BulletRenderer::Shutdown()
{
    m_InstanceView.Reset();
    m_InstanceBuffer.Reset();
    m_StyleBuffer.Reset();
    m_Shader.reset();
    m_Capacity = 0;
}

// ===== 細部 =====

bool BulletRenderer::EnsureCapacity(std::size_t count)
{
    if (count <= m_Capacity && m_InstanceBuffer) return true;

    std::size_t capacity = std::max(m_Capacity, kInitialCapacity);
    while (capacity < count)
    {
        capacity *= 2;
    }
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    if (!device) return false;

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(capacity * sizeof(BulletInstanceData));
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = sizeof(BulletInstanceData);
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    if (FAILED(device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf()))) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
    viewDesc.Format = DXGI_FORMAT_UNKNOWN;
    viewDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    viewDesc.Buffer.NumElements = static_cast<UINT>(capacity);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateShaderResourceView(buffer.Get(), &viewDesc, view.GetAddressOf()))) return false;

    m_InstanceBuffer = std::move(buffer);
    m_InstanceView = std::move(view);
    m_Capacity = capacity;
    return true;
}
