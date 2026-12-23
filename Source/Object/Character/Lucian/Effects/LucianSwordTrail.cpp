#include "Object/Character/Lucian/Effects/LucianSwordTrail.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/Texture.h"

#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kVertexShaderPath = "shader/SpriteVS.cso";
    constexpr const char* kPixelShaderPath = "shader/ParticlePS.cso";
    constexpr const char* kRefractionShaderPath = "shader/SwordTrailRefractionPS.cso";
}

// ===== 準備 =====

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
    if (cancelled.load() || !resources->LoadShader(kVertexShaderPath, kPixelShaderPath, error)) return false;
    return !cancelled.load() && resources->LoadShader(kVertexShaderPath, kRefractionShaderPath, error);
}

bool LucianSwordTrail::Initialize(const LucianSwordTrailStyleSet& styles, std::string& error)
{
    error.clear();
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::vector<std::shared_ptr<const Texture>> textures;
    std::size_t maxVertices = 0;
    for (const LucianSwordTrailSettings& style : styles.Styles)
    {
        textures.push_back(resources->LoadTexture(style.TexturePath, error, TextureSamplingMode::ColorSRGB));
        if (!textures.back()) return false;

        // 補間後の点は (記録点数 - 1) × (補間区間 + 1) + 1 以下。頂点は一点につき二つ。
        const std::size_t vertices = static_cast<std::size_t>(style.MaxPoints) * (static_cast<std::size_t>(style.Subdivisions) + 1) * 2;
        maxVertices = std::max(maxVertices, vertices);
    }
    const std::shared_ptr<const Shader> shader = resources->LoadShader(kVertexShaderPath, kPixelShaderPath, error);
    if (!shader) return false;

    const std::shared_ptr<const Shader> refractionShader = resources->LoadShader(kVertexShaderPath, kRefractionShaderPath, error);
    if (!refractionShader) return false;

    const std::size_t capacity = maxVertices * kMaxSegments;
    if (!m_Renderer.Initialize(capacity, shader, refractionShader, error)) return false;

    // 全て作成できてから置き換える。
    m_Styles = styles;
    m_Textures = std::move(textures);
    m_ScratchVertices.clear();
    m_ScratchVertices.reserve(capacity);
    m_Segments.clear();
    return true;
}

#if defined(_DEBUG)
void LucianSwordTrail::SetRefractionSettings(const LucianSwordTrailStyleSet& styles)
{
    for (LucianSwordTrailSettings& style : m_Styles.Styles)
    {
        // 渡される一覧は読み直したファイルのこともあり、種類の数が違いうるため名前で合わせる。
        const LucianSwordTrailSettings* source = styles.Find(style.Name);
        if (!source) continue;

        style.DistortionPixels = source->DistortionPixels;
        style.BrightnessGain = source->BrightnessGain;
    }
}
#endif

// ===== 毎フレーム =====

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

void LucianSwordTrail::Draw()
{
    if (m_Segments.empty()) return;

    std::vector<TrailDrawRange> ranges;
    m_ScratchVertices.clear();
    for (const Segment& segment : m_Segments)
    {
        // 二点以上で初めて帯になる。
        if (segment.Samples.size() < 2) continue;

        const std::size_t start = m_ScratchVertices.size();
        const std::size_t count = BuildVertices(segment, m_ScratchVertices);
        const LucianSwordTrailSettings& style = m_Styles.Styles[segment.StyleIndex];
        ranges.push_back({start, count, m_Textures[segment.StyleIndex].get(),
            style.Blend == LucianSwordTrailBlend::Additive, style.Blend == LucianSwordTrailBlend::Refraction,
            {style.DistortionPixels, style.BrightnessGain}});
    }
    m_Renderer.Draw(m_ScratchVertices, ranges, GetWorldMatrix());
}

// ===== 終了 =====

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

// ===== 細部 =====

bool LucianSwordTrail::HasRefractiveSegments() const
{
    return std::any_of(m_Segments.begin(), m_Segments.end(), [this](const Segment& segment)
    {
        return segment.Samples.size() >= 2 && m_Styles.Styles[segment.StyleIndex].Blend == LucianSwordTrailBlend::Refraction;
    });
}

float LucianSwordTrail::GetBladeStartRatio(std::string_view styleName) const
{
    const LucianSwordTrailSettings* style = m_Styles.Find(styleName);
    if (style)
    {
        return style->BladeStartRatio;
    }
    return 0.0f;
}

void LucianSwordTrail::StartSegment(std::size_t styleIndex, std::uint64_t streamId, bool isFollowingBody)
{
    if (m_Segments.size() >= kMaxSegments)
    {
        m_Segments.erase(m_Segments.begin());
    }
    Segment segment;
    segment.StyleIndex = styleIndex;
    segment.StreamId = streamId;
    segment.IsFollowingBody = isFollowingBody;
    m_Segments.push_back(std::move(segment));
}

void LucianSwordTrail::MoveFollowingSegments(const Vector3& displacement)
{
    if (m_Segments.empty()) return;

    const Vector3 localDisplacement = Vector3::TransformNormal(displacement, GetWorldMatrix().Invert());
    for (Segment& segment : m_Segments)
    {
        if (!segment.IsFollowingBody) continue;

        for (Sample& sample : segment.Samples)
        {
            sample.Root += localDisplacement;
            sample.Tip += localDisplacement;
        }
    }
    if (m_Segments.back().IsFollowingBody)
    {
        m_LastLocalTip += localDisplacement;
    }
}

void LucianSwordTrail::AddSample(std::string_view styleName, float swingSeconds, const Vector3& root, const Vector3& tip,
    std::uint64_t streamId, bool isFollowingBody)
{
    if (!IsActive()) return;

    const LucianSwordTrailSettings* style = m_Styles.Find(styleName);
    if (!style || swingSeconds < style->StartDelaySeconds) return;

    const Matrix world = GetWorldMatrix();
    const Matrix inverseWorld = world.Invert();
    const Vector3 localRoot = Vector3::Transform(root, inverseWorld);
    const Vector3 localTip = Vector3::Transform(tip, inverseWorld);
    const std::size_t styleIndex = static_cast<std::size_t>(style - m_Styles.Styles.data());
    std::size_t selected = m_Segments.size();
    for (std::size_t index = m_Segments.size(); index > 0; --index)
    {
        const Segment& segment = m_Segments[index - 1];
        if (segment.StreamId == streamId)
        {
            if (segment.IsOpen && segment.StyleIndex == styleIndex && !segment.Samples.empty() &&
                Vector3::Distance(Vector3::Transform(segment.Samples.back().Tip, world), tip) <= style->BreakDistance)
            {
                selected = index - 1;
            }
            break;
        }
    }
    if (selected == m_Segments.size())
    {
        StartSegment(styleIndex, streamId, isFollowingBody);
        selected = m_Segments.size() - 1;
    }
    std::vector<Sample>& samples = m_Segments[selected].Samples;
    samples.push_back({localRoot, localTip, 0.0f});
    const std::size_t maxPoints = static_cast<std::size_t>(style->MaxPoints);
    if (samples.size() > maxPoints)
    {
        samples.erase(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(samples.size() - maxPoints));
    }
    // 描画順の判定に使う位置は、最新の切っ先。
    m_LastLocalTip = localTip;
}

Vector3 LucianSwordTrail::GetRenderSortPosition() const
{
    return Vector3::Transform(m_LastLocalTip, GetWorldMatrix());
}

std::size_t LucianSwordTrail::BuildVertices(const Segment& segment, std::vector<Vertex3D>& outVertices) const
{
    const LucianSwordTrailSettings& style = m_Styles.Styles[segment.StyleIndex];
    const std::vector<Sample>& samples = segment.Samples;
    const std::size_t lastIndex = samples.size() - 1;
    const std::size_t divisions = static_cast<std::size_t>(style.Subdivisions) + 1;
    const std::size_t firstVertex = outVertices.size();

    // 刀根を v=0、切っ先を v=1 として一組の頂点を追加する。u は寿命に対する年齢で、最新が 0。
    const auto addPair = [&](const Vector3& root, const Vector3& tip, float ageSeconds, float ribbonProgress)
    {
        const float progress = std::clamp(ageSeconds / style.LifetimeSeconds, 0.0f, 1.0f);
        Color color = ColorSpace::SrgbToLinear(Color::Lerp(style.StartColor, style.EndColor, progress));
        color.x *= style.Intensity;
        color.y *= style.Intensity;
        color.z *= style.Intensity;
        Vertex3D vertex;
        vertex.Color = color;
        // ponytail: 帯の長さ方向の座標は既存の第2 UV で渡す。
        vertex.Uv1.x = ribbonProgress;
        // 切っ先の弧は保ち、古い側の刀根だけを切っ先へ寄せて尾を細くする。
        vertex.Position = Vector3::Lerp(root, tip, style.TailNarrowing * progress);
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
            const float ribbonProgress = (static_cast<float>(index) + t) / static_cast<float>(lastIndex);
            addPair(Vector3::CatmullRom(before.Root, from.Root, to.Root, after.Root, t),
                Vector3::CatmullRom(before.Tip, from.Tip, to.Tip, after.Tip, t),
                from.AgeSeconds + (to.AgeSeconds - from.AgeSeconds) * t, ribbonProgress);
        }
    }
    addPair(samples[lastIndex].Root, samples[lastIndex].Tip, samples[lastIndex].AgeSeconds, 1.0f);
    return outVertices.size() - firstVertex;
}
