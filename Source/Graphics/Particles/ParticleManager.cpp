#include "Graphics/Particles/ParticleManager.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"

#include "Math/MathUtil.h"

#include "Object/Sprite/SpriteBillboard.h"

#include "Resource/ResourceManager.h"

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Matrix;
using DirectX::SimpleMath::Vector3;

ParticleManager::ParticleManager() = default;
ParticleManager::~ParticleManager() = default;

namespace
{
    constexpr float kEpsilon = 0.0001f;

    // 寿命の進度から連番の何枚目を使うか。equalDuration は各枚を同じ長さで表示する。
    int FrameAtProgress(float progress, int count, bool isEqualDuration, float offset = 0.0f)
    {
        const int span = isEqualDuration ? count : count - 1;
        return static_cast<int>(std::clamp(progress * span + offset, 0.0f, static_cast<float>(count - 1)));
    }
}

std::shared_ptr<ParticleManager> ParticleManager::GetInstance()
{
    static const std::shared_ptr<ParticleManager> instance = std::shared_ptr<ParticleManager>(new ParticleManager());
    return instance;
}

void ParticleManager::Shutdown()
{
    Clear();
    m_Billboard.reset();
}

ParticleManager::EmitterId ParticleManager::CreateEmitter(const std::vector<std::string>& texturePaths, const ParticleEmitterSettings& settings, std::string& error)
{
    error.clear();
    if (texturePaths.empty())
    {
        error = "Particle emitter requires a texture.";
        return kInvalidEmitter;
    }
    Emitter emitter;
    emitter.Settings = settings;
    ParticleEmitterSettings& normalized = emitter.Settings;
    normalized.AtlasColumns = std::max(settings.AtlasColumns, 1);
    normalized.AtlasRows = std::max(settings.AtlasRows, 1);
    const long long atlasFrames = static_cast<long long>(normalized.AtlasColumns) * normalized.AtlasRows;
    if (atlasFrames > INT_MAX)
    {
        error = "Particle atlas has too many frames.";
        return kInvalidEmitter;
    }
    normalized.AtlasFrameStart = std::clamp(settings.AtlasFrameStart, 0, static_cast<int>(atlasFrames) - 1);
    normalized.AtlasPaddingPixels = std::max(settings.AtlasPaddingPixels, 0);
    normalized.FrameCount = std::clamp(settings.FrameCount, 1, static_cast<int>(atlasFrames) - normalized.AtlasFrameStart);
    normalized.MaxParticles = std::max<std::size_t>(settings.MaxParticles, 1);
    normalized.SpawnInterval = std::max(settings.SpawnInterval, 0.0f);
    normalized.SpawnCountMin = std::max(settings.SpawnCountMin, 0);
    normalized.SpawnCountMax = std::max(settings.SpawnCountMax, normalized.SpawnCountMin);
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return kInvalidEmitter;
    }
    for (const std::string& path : texturePaths)
    {
        std::shared_ptr<const Texture> texture = resources->LoadTexture(path, error, TextureSamplingMode::ColorSRGB);
        if (!texture) return kInvalidEmitter;

        emitter.Textures.push_back(std::move(texture));
    }
    if (!m_Billboard)
    {
        std::unique_ptr<SpriteBillboard> billboard = std::make_unique<SpriteBillboard>();
        if (!billboard->Initialize(emitter.Textures.front(), error, "shader/ParticlePS.cso")) return kInvalidEmitter;

        m_Billboard = std::move(billboard);
    }
    const EmitterId id = m_NextEmitter++;
    m_Emitters.emplace(id, std::move(emitter));
    return id;
}

void ParticleManager::SetEmissionEnabled(EmitterId id, bool isEnabled)
{
    if (IsValidEmitter(id))
    {
        m_Emitters.at(id).IsEmissionEnabled = isEnabled;
    }
}

void ParticleManager::SetEmitterPosition(EmitterId emitter, const Vector3& position)
{
    if (!IsValidEmitter(emitter))
    {
        return;
    }

    m_Emitters.at(emitter).Position = position;
}

void ParticleManager::SetEmitterAttachmentTransform(EmitterId emitter, const Matrix& localToWorld)
{
    if (IsValidEmitter(emitter))
    {
        m_Emitters.at(emitter).AttachmentTransform = localToWorld;
    }
}

void ParticleManager::UnregisterEmitter(EmitterId emitter)
{
    std::map<EmitterId, Emitter>::iterator it = m_Emitters.find(emitter);
    if (it == m_Emitters.end())
    {
        return;
    }
    it->second.IsEmissionEnabled = false;
    it->second.IsRegistered = false;
    if (it->second.AliveCount == 0)
    {
        m_Emitters.erase(it);
    }
}

std::size_t ParticleManager::GetAliveParticleCount(EmitterId emitter) const
{
    const std::map<EmitterId, Emitter>::const_iterator it = m_Emitters.find(emitter);
    if (it != m_Emitters.end())
    {
        return it->second.AliveCount;
    }
    return 0;
}

void ParticleManager::ClearEmitter(EmitterId emitter)
{
    std::map<EmitterId, Emitter>::iterator it = m_Emitters.find(emitter);
    if (it == m_Emitters.end())
    {
        return;
    }
    std::erase_if(m_Particles, [emitter](const Particle& particle) { return particle.Emitter == emitter; });
    it->second.AliveCount = 0;
    it->second.SpawnAccumulator = 0.0f;
    if (!it->second.IsRegistered)
    {
        m_Emitters.erase(it);
    }
}

void ParticleManager::Emit(EmitterId emitter, std::size_t count)
{
    if (!IsValidEmitter(emitter))
    {
        return;
    }

    Emitter& source = m_Emitters.at(emitter);
    const std::size_t remaining =
        (source.Settings.MaxParticles > source.AliveCount) ? source.Settings.MaxParticles - source.AliveCount : 0;
    const std::size_t spawnCount = std::min(count, remaining);
    for (std::size_t i = 0; i < spawnCount; ++i)
    {
        SpawnParticle(emitter);
    }
}

void ParticleManager::Clear()
{
    m_Particles.clear();
    m_Emitters.clear();
}

void ParticleManager::Update(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    const float safeDeltaTime = deltaTime;
    for (auto& [emitterId, emitter] : m_Emitters)
    {
        if (!emitter.IsRegistered || !emitter.IsEmissionEnabled)
        {
            continue;
        }

        const ParticleEmitterSettings& settings = emitter.Settings;
        if (settings.SpawnInterval <= kEpsilon || settings.SpawnCountMax <= 0)
        {
            continue;
        }

        emitter.SpawnAccumulator += safeDeltaTime;
        int safety = 0;
        while (emitter.SpawnAccumulator >= settings.SpawnInterval && safety < 64)
        {
            emitter.SpawnAccumulator -= settings.SpawnInterval;
            Emit(emitterId, static_cast<std::size_t>(RandomInt(settings.SpawnCountMin, settings.SpawnCountMax)));
            ++safety;
        }
        if (safety == 64)
        {
            emitter.SpawnAccumulator = 0.0f;
        }
    }

    for (std::size_t i = 0; i < m_Particles.size();)
    {
        Particle& particle = m_Particles[i];
        float particleDeltaTime = safeDeltaTime;
        if (particle.SpawnDelay > 0.0f)
        {
            const float elapsed = std::min(particle.SpawnDelay, particleDeltaTime);
            particle.SpawnDelay -= elapsed;
            particleDeltaTime -= elapsed;
            if (particle.SpawnDelay > 0.0f)
            {
                ++i;
                continue;
            }
        }
        particle.Age += particleDeltaTime;
        if (particle.Age >= particle.LifeTime)
        {
            if (m_Emitters.at(particle.Emitter).AliveCount > 0)
            {
                --m_Emitters.at(particle.Emitter).AliveCount;
            }
            particle = std::move(m_Particles.back());
            m_Particles.pop_back();
            continue;
        }

        const ParticleEmitterSettings& settings = m_Emitters.at(particle.Emitter).Settings;
        particle.Velocity.y -= settings.Gravity * particleDeltaTime;
        particle.Position += particle.Velocity * particleDeltaTime;
        particle.Rotation += particle.RotationSpeed * particleDeltaTime;
        ++i;
    }
    std::erase_if(m_Emitters,
                  [](const std::pair<const EmitterId, Emitter>& entry) { return !entry.second.IsRegistered && entry.second.AliveCount == 0; });
}

void ParticleManager::Draw()
{
    if (!m_Billboard || m_Particles.empty()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context) return;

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
    for (const Particle& particle : m_Particles)
    {
        if (particle.SpawnDelay > 0.0f) continue;

        const ParticleManager::Emitter& emitter = m_Emitters.at(particle.Emitter);
        const ParticleEmitterSettings& settings = emitter.Settings;
        renderer->SetBlendMode(settings.IsAdditive ? Renderer::BlendMode::IsAdditive : Renderer::BlendMode::Alpha);
        const float progress = MathUtil::Clamp01(particle.Age / particle.LifeTime);
        const std::size_t textureIndex = settings.IsTextureSequenceEnabled
            ? static_cast<std::size_t>(FrameAtProgress(progress, static_cast<int>(emitter.Textures.size()), true))
            : particle.TextureIndex;
        if (emitter.Textures.empty())
        {
            continue;
        }
        const std::shared_ptr<const Texture>& texture = emitter.Textures[std::min(textureIndex, emitter.Textures.size() - 1)];
        if (!texture)
        {
            continue;
        }
        m_Billboard->SetTexture(texture);
        float frameProgress = progress;
        if (settings.AnimationLoopSeconds > 0.0f)
        {
            frameProgress = std::fmod(particle.Age, settings.AnimationLoopSeconds) / settings.AnimationLoopSeconds;
        }
        const int relativeFrame = settings.IsAtlasFrameRandom ? particle.AtlasFrame :
            FrameAtProgress(frameProgress, settings.FrameCount, settings.IsTextureSequenceEnabled, particle.FrameOffset);
        const int frame = settings.AtlasFrameStart + relativeFrame;
        const float cellWidth = 1.0f / settings.AtlasColumns;
        const float cellHeight = 1.0f / settings.AtlasRows;
        m_Billboard->SetUV({(frame % settings.AtlasColumns) * cellWidth,
            (frame / settings.AtlasColumns) * cellHeight}, {cellWidth, cellHeight});
        m_Billboard->SetFramePaddingPixels(settings.AtlasPaddingPixels);
        const float scale = particle.StartScale + (particle.EndScale - particle.StartScale) * progress;
        Transform& transform = m_Billboard->GetTransform();
        float height = scale;
        if (settings.IsFrameAspectRatioUsed)
        {
            const float frameWidth = static_cast<float>(texture->GetWidth()) * cellWidth;
            const float frameHeight = static_cast<float>(texture->GetHeight()) * cellHeight;
            height *= frameHeight / frameWidth;
        }
        transform.SetScale({scale, height, scale});
        transform.SetRotation({0.0f, 0.0f, particle.Rotation});
        // 設定色の補間は従来どおり行い、描画時に RGB だけをリニアへ変換する。
        Color color = Color::Lerp(particle.StartColor, particle.EndColor, progress);
        float alphaProgress = 0.0f;
        if (settings.FadeOutStart < 1.0f && progress > settings.FadeOutStart)
        {
            alphaProgress = (progress - settings.FadeOutStart) / (1.0f - settings.FadeOutStart);
        }
        color.w = particle.StartColor.w + (particle.EndColor.w - particle.StartColor.w) * alphaProgress;
        if (settings.FadeInEnd > 0.0f && progress < settings.FadeInEnd)
        {
            color.w *= progress / settings.FadeInEnd;
        }
        m_Billboard->SetColor(ColorSpace::SrgbToLinear(color));
        Matrix particleFrame = Matrix::CreateTranslation(particle.Position);
        if (emitter.AttachmentTransform.has_value())
        {
            particleFrame *= *emitter.AttachmentTransform;
        }
        if (settings.Facing == ParticleFacing::Cross)
        {
            const Matrix crossedFrame = Matrix::CreateRotationX(DirectX::XM_PIDIV2) * particleFrame;
            m_Billboard->DrawInFrame(particleFrame);
            m_Billboard->DrawInFrame(crossedFrame);
        }
        else
        {
            transform.SetPosition(particleFrame.Translation());
            m_Billboard->Draw();
        }
    }
    context->OMSetBlendState(blend.Get(), factors, mask);
    context->OMSetDepthStencilState(depth.Get(), stencil);
    context->RSSetState(raster.Get());
    ID3D11SamplerState* restoredSampler = sampler.Get();
    context->PSSetSamplers(ShaderSlots::DefaultSampler, 1, &restoredSampler);
}

float ParticleManager::RandomFloat(float minValue, float maxValue)
{
    if (minValue > maxValue)
    {
        std::swap(minValue, maxValue);
    }
    std::uniform_real_distribution<float> distribution(minValue, maxValue);
    return distribution(m_Random);
}

int ParticleManager::RandomInt(int minValue, int maxValue)
{
    if (minValue > maxValue)
    {
        std::swap(minValue, maxValue);
    }
    std::uniform_int_distribution<int> distribution(minValue, maxValue);
    return distribution(m_Random);
}

Vector3 ParticleManager::GenerateVelocity(const ParticleEmitterSettings& settings)
{
    if (settings.VelocityDistribution == ParticleVelocityMode::AxisRange)
    {
        return Vector3(RandomFloat(settings.VelocityMin.x, settings.VelocityMax.x),
                       RandomFloat(settings.VelocityMin.y, settings.VelocityMax.y),
                       RandomFloat(settings.VelocityMin.z, settings.VelocityMax.z));
    }

    Vector3 direction;
    for (;;)
    {
        direction = Vector3(RandomFloat(-1.0f, 1.0f), RandomFloat(-1.0f, 1.0f), RandomFloat(-1.0f, 1.0f));
        if (direction.LengthSquared() > kEpsilon && direction.LengthSquared() <= 1.0f)
        {
            break;
        }
    }
    if (settings.VelocityDistribution == ParticleVelocityMode::Hemisphere)
    {
        direction.y = std::abs(direction.y);
    }
    direction.Normalize();
    const float speed = RandomFloat(settings.SpeedMin, settings.SpeedMax);
    return direction * speed;
}

void ParticleManager::SpawnParticle(EmitterId emitterId)
{
    if (!IsValidEmitter(emitterId))
    {
        return;
    }

    Emitter& emitter = m_Emitters.at(emitterId);
    if (emitter.AliveCount >= emitter.Settings.MaxParticles)
    {
        return;
    }

    const ParticleEmitterSettings& settings = emitter.Settings;
    Particle particle;
    const float angle = RandomFloat(0.0f, DirectX::XM_2PI);
    const float radius = RandomFloat(settings.SpawnRadiusMin, settings.SpawnRadiusMax);
    particle.Position = emitter.Position + Vector3(std::cos(angle) * radius,
        RandomFloat(settings.SpawnHeightMin, settings.SpawnHeightMax), std::sin(angle) * radius);
    particle.SpawnDelay = RandomFloat(settings.SpawnDelayMin, settings.SpawnDelayMax);
    particle.Velocity = GenerateVelocity(settings);
    particle.LifeTime = std::max(RandomFloat(settings.LifeTimeMin, settings.LifeTimeMax), kEpsilon);
    particle.StartScale = RandomFloat(settings.StartScaleMin, settings.StartScaleMax);
    particle.EndScale = RandomFloat(settings.EndScaleMin, settings.EndScaleMax);
    particle.StartColor = settings.StartColor;
    particle.EndColor = settings.EndColor;
    particle.Rotation = RandomFloat(settings.RotationMin, settings.RotationMax);
    particle.RotationSpeed = RandomFloat(settings.RotationSpeedMin, settings.RotationSpeedMax);
    particle.FrameOffset = RandomFloat(settings.FrameOffsetMin, settings.FrameOffsetMax);
    if (settings.IsAtlasFrameRandom)
    {
        particle.AtlasFrame = RandomInt(0, settings.FrameCount - 1);
    }
    particle.TextureIndex = static_cast<std::size_t>(RandomInt(0, static_cast<int>(emitter.Textures.size()) - 1));
    particle.Emitter = emitterId;
    m_Particles.emplace_back(std::move(particle));
    ++emitter.AliveCount;
}

bool ParticleManager::IsValidEmitter(EmitterId emitter) const
{
    const std::map<EmitterId, Emitter>::const_iterator it = m_Emitters.find(emitter);
    return it != m_Emitters.end() && it->second.IsRegistered;
}
