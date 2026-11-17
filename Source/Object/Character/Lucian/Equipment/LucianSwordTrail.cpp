#include "Object/Character/Lucian/Equipment/LucianSwordTrail.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"

#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kVertexShaderPath = "shader/SpriteVS.cso";
    constexpr const char* kPixelShaderPath = "shader/ParticlePS.cso";

    // 強度を Styles の添字へ。None は呼び出し側で除外済み。
    std::size_t ToStyleIndex(HitStrength strength)
    {
        return static_cast<std::size_t>(strength) - 1;
    }
}

bool LucianSwordTrail::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    LucianSwordTrailStyleSet styles;
    if (cancelled.load() || !LucianSwordTrailLoader::Load(styles, error)) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    for (const LucianSwordTrailSettings& style : styles.Styles)
    {
        if (cancelled.load() || !resources->LoadTexture(style.TexturePath, error, TextureSamplingMode::ColorSRGB)) return false;
    }
    return !cancelled.load() && resources->LoadShader(kVertexShaderPath, kPixelShaderPath, error);
}

bool LucianSwordTrail::Initialize(const LucianSwordTrailStyleSet& styles, std::string& error)
{
    error.clear();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11Device* device = (renderer) ? renderer->GetDevice() : nullptr;
    if (!device)
    {
        error = "Renderer must be ready to create the sword trail.";
        return false;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::array<std::shared_ptr<const Texture>, LucianSwordTrailStyleSet::kStyleCount> textures;
    std::size_t maxVertices = 0;
    for (std::size_t index = 0; index < styles.Styles.size(); ++index)
    {
        const LucianSwordTrailSettings& style = styles.Styles[index];
        textures[index] = resources->LoadTexture(style.TexturePath, error, TextureSamplingMode::ColorSRGB);
        if (!textures[index]) return false;

        // 補間後の点は (記録点数 - 1) × (補間区間 + 1) + 1 以下。頂点は一点につき二つ。
        const std::size_t vertices = static_cast<std::size_t>(style.MaxPoints) * (static_cast<std::size_t>(style.Subdivisions) + 1) * 2;
        maxVertices = std::max(maxVertices, vertices);
    }
    std::shared_ptr<const Shader> shader = resources->LoadShader(kVertexShaderPath, kPixelShaderPath, error);
    if (!shader) return false;

    const std::size_t capacity = maxVertices * kMaxSegments;
    if (capacity > std::numeric_limits<UINT>::max() / sizeof(Vertex3D))
    {
        error = "Sword trail maxPoints and subdivisions are too large for one vertex buffer.";
        return false;
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(sizeof(Vertex3D) * capacity);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    if (FAILED(device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf())))
    {
        error = "Failed to create sword trail vertex buffer.";
        return false;
    }
    // 全て作成できてから置き換える。
    m_Styles = styles;
    m_Textures = std::move(textures);
    m_Shader = std::move(shader);
    m_VertexBuffer = std::move(buffer);
    m_VertexCapacity = capacity;
    m_ScratchVertices.clear();
    m_ScratchVertices.reserve(capacity);
    m_Segments.clear();
    return true;
}

float LucianSwordTrail::GetBladeStartRatio(HitStrength strength) const
{
    const LucianSwordTrailSettings* style = m_Styles.Find(strength);
    if (style)
    {
        return style->BladeStartRatio;
    }
    return 0.0f;
}

void LucianSwordTrail::StartSegment(std::size_t styleIndex, std::uint64_t streamId)
{
    if (m_Segments.size() >= kMaxSegments)
    {
        m_Segments.erase(m_Segments.begin());
    }
    Segment segment;
    segment.StyleIndex = styleIndex;
    segment.StreamId = streamId;
    m_Segments.push_back(std::move(segment));
}

void LucianSwordTrail::EndSegment(std::uint64_t streamId)
{
    for (Segment& segment : m_Segments)
    {
        if (segment.StreamId == streamId)
        {
            segment.IsOpen = false;
        }
    }
}

void LucianSwordTrail::AddSample(HitStrength strength, const Vector3& root, const Vector3& tip, std::uint64_t streamId)
{
    if (!IsActive()) return;

    const LucianSwordTrailSettings* style = m_Styles.Find(strength);
    if (!style) return;

    const std::size_t styleIndex = ToStyleIndex(strength);
    std::size_t selected = m_Segments.size();
    for (std::size_t index = m_Segments.size(); index > 0; --index)
    {
        const Segment& segment = m_Segments[index - 1];
        if (segment.StreamId == streamId)
        {
            if (segment.IsOpen && segment.StyleIndex == styleIndex && !segment.Samples.empty() &&
                Vector3::Distance(segment.Samples.back().Tip, tip) <= style->BreakDistance)
            {
                selected = index - 1;
            }
            break;
        }
    }
    if (selected == m_Segments.size())
    {
        StartSegment(styleIndex, streamId);
        selected = m_Segments.size() - 1;
    }
    std::vector<Sample>& samples = m_Segments[selected].Samples;
    samples.push_back({root, tip, 0.0f});
    const std::size_t maxPoints = static_cast<std::size_t>(style->MaxPoints);
    if (samples.size() > maxPoints)
    {
        samples.erase(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(samples.size() - maxPoints));
    }
    // 描画順の判定に使う位置は、最新の切っ先。
    GetTransform().SetPosition(tip);
}

void LucianSwordTrail::Update(float deltaTime)
{
    // 停止中と時間が不正なフレームは、点を老化させない。
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    for (Segment& segment : m_Segments)
    {
        const float lifetime = m_Styles.Styles[segment.StyleIndex].LifetimeSeconds;
        for (Sample& sample : segment.Samples)
        {
            sample.AgeSeconds += deltaTime;
        }
        std::erase_if(segment.Samples, [lifetime](const Sample& sample) { return sample.AgeSeconds >= lifetime; });
    }
    std::erase_if(m_Segments, [](const Segment& segment) { return segment.Samples.empty(); });
}

std::size_t LucianSwordTrail::BuildVertices(const Segment& segment, std::vector<Vertex3D>& outVertices) const
{
    const LucianSwordTrailSettings& style = m_Styles.Styles[segment.StyleIndex];
    const std::vector<Sample>& samples = segment.Samples;
    const std::size_t lastIndex = samples.size() - 1;
    const std::size_t divisions = static_cast<std::size_t>(style.Subdivisions) + 1;
    const std::size_t firstVertex = outVertices.size();

    // 刀根を v=0、切っ先を v=1 として一組の頂点を追加する。u は寿命に対する年齢で、最新が 0。
    const auto addPair = [&](const Vector3& root, const Vector3& tip, float ageSeconds)
    {
        const float progress = std::clamp(ageSeconds / style.LifetimeSeconds, 0.0f, 1.0f);
        // 色の補間は設定色のまま行い、RGB だけをリニアへ変換して強度を掛ける。
        Color color = ColorSpace::SrgbToLinear(Color::Lerp(style.StartColor, style.EndColor, progress));
        color.x *= style.Intensity;
        color.y *= style.Intensity;
        color.z *= style.Intensity;
        Vertex3D vertex;
        vertex.Color = color;
        vertex.Position = root;
        vertex.Uv = {progress, 0.0f};
        outVertices.push_back(vertex);
        vertex.Position = tip;
        vertex.Uv = {progress, 1.0f};
        outVertices.push_back(vertex);
    };
    for (std::size_t index = 0; index < lastIndex; ++index)
    {
        // 端点は複製して Catmull-Rom の前後の制御点にする。
        const Sample& before = samples[(index == 0) ? 0 : index - 1];
        const Sample& from = samples[index];
        const Sample& to = samples[index + 1];
        const Sample& after = samples[std::min(index + 2, lastIndex)];
        for (std::size_t step = 0; step < divisions; ++step)
        {
            const float t = static_cast<float>(step) / static_cast<float>(divisions);
            addPair(Vector3::CatmullRom(before.Root, from.Root, to.Root, after.Root, t),
                Vector3::CatmullRom(before.Tip, from.Tip, to.Tip, after.Tip, t),
                from.AgeSeconds + (to.AgeSeconds - from.AgeSeconds) * t);
        }
    }
    addPair(samples[lastIndex].Root, samples[lastIndex].Tip, samples[lastIndex].AgeSeconds);
    return outVertices.size() - firstVertex;
}

void LucianSwordTrail::Draw()
{
    if (m_Segments.empty() || !m_Shader || !m_VertexBuffer) return;

    struct DrawRange
    {
        std::size_t StyleIndex = 0;
        std::size_t Start = 0;
        std::size_t Count = 0;
    };
    std::vector<DrawRange> ranges;
    m_ScratchVertices.clear();
    for (const Segment& segment : m_Segments)
    {
        // 二点以上で初めて帯になる。
        if (segment.Samples.size() < 2) continue;

        const std::size_t start = m_ScratchVertices.size();
        const std::size_t count = BuildVertices(segment, m_ScratchVertices);
        ranges.push_back({segment.StyleIndex, start, count});
    }
    if (ranges.empty() || m_ScratchVertices.size() > m_VertexCapacity) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_VertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;

    std::memcpy(mapped.pData, m_ScratchVertices.data(), sizeof(Vertex3D) * m_ScratchVertices.size());
    context->Unmap(m_VertexBuffer.Get(), 0);

    // 深度は読み取り専用。呼び出し元の描画状態を保存して戻す。
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
    FLOAT factors[4]{};
    UINT mask = 0, stencil = 0;
    context->OMGetBlendState(blend.GetAddressOf(), factors, &mask);
    context->OMGetDepthStencilState(depth.GetAddressOf(), &stencil);
    context->RSGetState(raster.GetAddressOf());
    context->PSGetSamplers(ShaderSlots::DefaultSampler, 1, sampler.GetAddressOf());
    renderer->SetCullMode(D3D11_CULL_NONE);
    renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
    renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
    renderer->SetWorldMatrix(Matrix::Identity);
    m_Shader->SetGpu();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11Buffer* buffer = m_VertexBuffer.Get();
    constexpr UINT kStride = sizeof(Vertex3D), kOffset = 0;
    context->IASetVertexBuffers(0, 1, &buffer, &kStride, &kOffset);
    for (const DrawRange& range : ranges)
    {
        const LucianSwordTrailSettings& style = m_Styles.Styles[range.StyleIndex];
        const std::shared_ptr<const Texture>& texture = m_Textures[range.StyleIndex];
        if (!texture) continue;

        renderer->SetBlendMode((style.Blend == LucianSwordTrailBlend::Additive) ?
            Renderer::BlendMode::IsAdditive : Renderer::BlendMode::Alpha);
        texture->SetGpu(ShaderSlots::DiffuseTexture);
        context->Draw(static_cast<UINT>(range.Count), static_cast<UINT>(range.Start));
    }
    context->OMSetBlendState(blend.Get(), factors, mask);
    context->OMSetDepthStencilState(depth.Get(), stencil);
    context->RSSetState(raster.Get());
    ID3D11SamplerState* restoredSampler = sampler.Get();
    context->PSSetSamplers(ShaderSlots::DefaultSampler, 1, &restoredSampler);
}
