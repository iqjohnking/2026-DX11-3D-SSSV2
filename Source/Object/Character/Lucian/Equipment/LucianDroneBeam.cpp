#include "Object/Character/Lucian/Equipment/LucianDroneBeam.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Collision/CollisionSystem.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Character/Lucian/Equipment/LucianDrone.h"
#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr std::size_t kGatherCount = 26;
    constexpr std::size_t kBeamSectionCount = 40;
    constexpr std::size_t kSpiralCount = 2;
    constexpr std::size_t kSpiralSectionCount = 180;
    // 線は開きながらこの割合で光を集め始め、引き絞りのこの割合で集め終わる。残りは玉が縮む溜め。
    constexpr float kGatherStartRatio = 0.6f;
    constexpr float kGatherEndRatio = 0.84f;
    // 一本の筋が集まるまでの秒数。
    constexpr float kGatherRaySeconds = 0.24f;
    constexpr float kFlashSeconds = 0.12f;
    // 光の筋が一周する長さ（ワールド単位）。
    constexpr float kSpiralPitch = 4.5f;
    // 引き絞り（筋・玉・線）と射撃（三層の光線・閃光・巻く筋）で使う最大の頂点数。
    constexpr std::size_t kMaxVertexCount = (kGatherCount + 3 + 3 + 2) * 4 + 3 * kBeamSectionCount * 2 +
        kSpiralCount * kSpiralSectionCount * 2;

    float EaseOut(float t)
    {
        const float remaining = 1.0f - t;
        return 1.0f - remaining * remaining * remaining;
    }

    Color MakeColor(const Vector3& rgb, float strength)
    {
        return {rgb.x * strength, rgb.y * strength, rgb.z * strength, 1.0f};
    }
}

// ===== 準備 =====

bool LucianDroneBeam::PreloadResources(const LucianDroneBeamSettings& settings, const std::atomic_bool& cancelled, std::string& error)
{
    if (!ParticleEffectLoader::Preload(settings.HitEffect, cancelled, error)) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    return !cancelled.load() && resources->LoadTexture("assets/texture/particle/soft_glow.png", error) &&
        resources->LoadShader("shader/SpriteVS.cso", "shader/ParticlePS.cso", error) &&
        resources->LoadShader("shader/SpriteVS.cso", "shader/SwordTrailRefractionPS.cso", error) && !cancelled.load();
}

bool LucianDroneBeam::Initialize(const LucianDroneBeamSettings& settings, std::string& error)
{
    m_HitEffect = ParticleEffectLoader::Create(settings.HitEffect, error);
    if (!m_HitEffect) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    m_Texture = resources->LoadTexture("assets/texture/particle/soft_glow.png", error);
    if (!m_Texture) return false;

    const std::shared_ptr<const Shader> shader = resources->LoadShader("shader/SpriteVS.cso", "shader/ParticlePS.cso", error);
    if (!shader) return false;

    // 帯の描画は屈折用のシェーダーも必要とする。光線は使わない。
    const std::shared_ptr<const Shader> refractionShader = resources->LoadShader("shader/SpriteVS.cso", "shader/SwordTrailRefractionPS.cso", error);
    if (!refractionShader) return false;

    m_Vertices.reserve(kMaxVertexCount);
    return m_Renderer.Initialize(kMaxVertexCount, shader, refractionShader, error);
}

// ===== 開始 =====

bool LucianDroneBeam::Fire(const LucianDroneBeamSettings& settings, LucianDrone& drone)
{
    m_FiredDirection = drone.AimMuzzle();
    if (!m_FiredDirection) return false;

    m_Settings = settings;
    m_ShotSeconds = 0.0f;
    m_IsCharging = false;
    m_IsShotVisible = true;
    // 光線が止まった壁にも、敵に当たった時と同じ効果を出す。
    if (UpdateLine(drone))
    {
        EmitHitEffect(m_EndPoint, *m_FiredDirection);
    }
    return true;
}

// ===== 毎フレーム =====

void LucianDroneBeam::FollowDrone(const LucianDroneBeamSettings& settings, const LucianDrone& drone,
    const std::optional<std::pair<float, float>>& chargeSeconds)
{
    if (chargeSeconds && !m_FiredDirection)
    {
        m_Settings = settings;
        m_DronePosition = drone.GetWorldPosition();
        m_MuzzlePosition = drone.GetMuzzlePosition();
        m_ChargeSeconds = chargeSeconds->first;
        m_ChargeTotalSeconds = chargeSeconds->second;
        m_IsCharging = m_ChargeTotalSeconds > 0.0f;
        return;
    }
    m_IsCharging = false;
    if (!IsFiring()) return;

    if (!m_FiredDirection)
    {
        Stop();
        return;
    }
    UpdateLine(drone);
}

void LucianDroneBeam::Update(float deltaTime)
{
    if (!m_IsShotVisible || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    m_ShotSeconds += deltaTime;
    if (m_ShotSeconds >= m_Settings.Seconds + m_Settings.AfterglowSeconds)
    {
        m_IsShotVisible = false;
    }
}

void LucianDroneBeam::Draw()
{
    if ((!m_IsCharging && !m_IsShotVisible) || !m_Texture) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    m_CameraPosition = renderer->GetCameraPosition();
    m_Vertices.clear();
    m_Ranges.clear();
    if (m_IsCharging)
    {
        BuildMarks();
        BuildGather();
        BuildOrb();
    }
    if (m_IsShotVisible)
    {
        BuildSpirals();
        if (IsFiring())
        {
            BuildBeam();
            BuildMuzzleFlash();
        }
    }
    m_Renderer.Draw(m_Vertices, m_Ranges, Matrix::Identity);
}

// ===== 細部 =====

bool LucianDroneBeam::UpdateLine(const LucianDrone& drone)
{
    m_StartPoint = drone.GetMuzzlePosition();
    m_EndPoint = m_StartPoint + *m_FiredDirection * m_Settings.Length;
    // 最初の壁で光線を止める。
    float hitT = 1.0f;
    if (!CollisionSystem::GetInstance()->RaycastStage({m_StartPoint, m_EndPoint}, hitT) || hitT >= 1.0f) return false;

    m_EndPoint = Vector3::Lerp(m_StartPoint, m_EndPoint, hitT);
    return true;
}

std::optional<BoundingCapsule> LucianDroneBeam::GetAttackCapsule(float radius) const
{
    if (!IsFiring()) return std::nullopt;

    return BoundingCapsule{m_StartPoint, m_EndPoint, radius};
}

void LucianDroneBeam::EmitHitEffect(const Vector3& position, const Vector3& direction)
{
    m_HitEffect->SetDirection(-direction);
    m_HitEffect->EmitAt(position);
}

// 一点に重なった三本の縦線が、伸びながら左右へ開いて散る。
void LucianDroneBeam::BuildMarks()
{
    const float progress = m_ChargeSeconds / m_Settings.MarkSeconds;
    if (progress >= 1.0f) return;

    const float open = EaseOut(progress);
    const float strength = 1.0f - progress * progress;
    const float length = m_Settings.MarkLength;
    const Vector3 right = GetSide(m_DronePosition, Vector3::Up);
    const Vector3 base = m_DronePosition + Vector3::Up * (length * (0.35f + 0.35f * open));
    constexpr std::array<float, 3> kOffsets{-1.0f, 0.0f, 1.0f};
    for (const float offset : kOffsets)
    {
        // 中央の一本を長くし、外側は少し高い位置へ開く。
        const float halfLength = length * (0.2f + 0.8f * open) * (offset == 0.0f ? 0.6f : 0.42f);
        const Vector3 center = base + right * (offset * length * 0.32f * open) + Vector3::Up * (std::abs(offset) * length * 0.08f * open);
        AddStreak(center - Vector3::Up * halfLength, center + Vector3::Up * halfLength, length * 0.055f,
            MakeColor(m_Settings.CoreColor, strength * 0.6f));
    }
}

// 四方の離れた位置から、細い光が加速しながら砲口へ吸い込まれる。
void LucianDroneBeam::BuildGather()
{
    const float startSeconds = m_Settings.MarkSeconds * kGatherStartRatio;
    const float lastStartSeconds = std::max(startSeconds, m_ChargeTotalSeconds * kGatherEndRatio - kGatherRaySeconds);
    const float goldenAngle = DirectX::XM_PI * (3.0f - std::sqrt(5.0f));
    for (std::size_t index = 0; index < kGatherCount; ++index)
    {
        const float order = static_cast<float>(index) / static_cast<float>(kGatherCount - 1);
        const float progress = (m_ChargeSeconds - std::lerp(startSeconds, lastStartSeconds, order)) / kGatherRaySeconds;
        if (progress <= 0.0f || progress >= 1.0f) continue;

        // 球面に偏りなく散らした向き。高さは順番と切り離し、同じ側から続けて来ないようにする。
        const float height = 1.0f - 2.0f * std::fmod((static_cast<float>(index) + 0.5f) * 0.618034f, 1.0f);
        const float horizontal = std::sqrt(1.0f - height * height);
        const float angle = goldenAngle * static_cast<float>(index);
        const Vector3 direction(horizontal * std::cos(angle), height, horizontal * std::sin(angle));

        const float headDistance = m_Settings.GatherDistance * (1.0f - progress * progress);
        const float tailDistance = std::min(m_Settings.GatherDistance, headDistance + m_Settings.GatherDistance * 0.45f * progress);
        AddStreak(m_MuzzlePosition + direction * tailDistance, m_MuzzlePosition + direction * headDistance, 0.03f,
            MakeColor(m_Settings.GlowColor, 0.4f + 1.6f * progress));
    }
}

// 光が集まるほど膨らみ、放つ直前に一点へ縮んで最も明るくなる。
void LucianDroneBeam::BuildOrb()
{
    const float startSeconds = m_Settings.MarkSeconds;
    const float fullSeconds = m_ChargeTotalSeconds * kGatherEndRatio;
    const float growth = std::clamp((m_ChargeSeconds - startSeconds) / std::max(fullSeconds - startSeconds, 1.0e-3f), 0.0f, 1.0f);
    if (growth <= 0.0f) return;

    const float squeeze = std::clamp((m_ChargeSeconds - fullSeconds) / (m_ChargeTotalSeconds - fullSeconds), 0.0f, 1.0f);
    const float pulse = 1.0f + 0.07f * std::sin(m_ChargeSeconds * 45.0f);
    const float radius = m_Settings.OrbRadius * growth * pulse * std::lerp(1.0f, 0.3f, EaseOut(squeeze));
    AddGlow(m_MuzzlePosition, radius * 2.6f, MakeColor(m_Settings.GlowColor, 0.5f + 0.5f * growth));
    AddGlow(m_MuzzlePosition, radius, MakeColor(m_Settings.CoreColor, 0.5f + 0.5f * growth + squeeze));
}

// 放った瞬間が最も太く、細くなりながら芯が明るくなる。外側の光ほど先に細る。
void LucianDroneBeam::BuildBeam()
{
    const float remaining = 1.0f - m_ShotSeconds / m_Settings.Seconds;
    const float glowScale = remaining * remaining;
    const float coreScale = std::sqrt(remaining);
    AddBeamLayer(m_Settings.GlowRadius * (0.35f + 0.65f * glowScale) * coreScale, MakeColor(m_Settings.GlowColor, 0.35f + 0.65f * remaining));
    AddBeamLayer(std::lerp(m_Settings.CoreRadius, m_Settings.GlowRadius, 0.35f) * coreScale, MakeColor(m_Settings.GlowColor, 1.0f));
    AddBeamLayer(m_Settings.CoreRadius * coreScale, MakeColor(m_Settings.CoreColor, 1.5f - 0.5f * remaining));
}

void LucianDroneBeam::BuildMuzzleFlash()
{
    // 光線が出ている間は砲口も光り続け、最初の一瞬だけ大きく弾ける。
    const float remaining = 1.0f - m_ShotSeconds / m_Settings.Seconds;
    AddGlow(m_StartPoint, m_Settings.GlowRadius * std::sqrt(remaining), MakeColor(m_Settings.CoreColor, 0.6f * remaining));
    if (m_ShotSeconds >= kFlashSeconds) return;

    const float progress = m_ShotSeconds / kFlashSeconds;
    AddGlow(m_StartPoint, m_Settings.GlowRadius * std::lerp(1.6f, 2.8f, EaseOut(progress)), MakeColor(m_Settings.GlowColor, 1.5f * (1.0f - progress)));
}

// 光線の周りを巻く二本の筋。光線が消えた後は外へほどけながら薄れる。
void LucianDroneBeam::BuildSpirals()
{
    Vector3 direction = m_EndPoint - m_StartPoint;
    const float length = direction.Length();
    if (length <= 1.0e-3f) return;

    direction /= length;
    Vector3 right = direction.Cross(Vector3::Up);
    if (right.LengthSquared() <= 1.0e-6f)
    {
        right = Vector3::Right;
    }
    right.Normalize();
    const Vector3 up = right.Cross(direction);

    const float progress = m_ShotSeconds / (m_Settings.Seconds + m_Settings.AfterglowSeconds);
    const float fade = (1.0f - progress) * (1.0f - progress);
    const float spiralRadius = m_Settings.GlowRadius * (0.3f + 0.6f * EaseOut(progress));
    const Color color = MakeColor(m_Settings.GlowColor, 1.2f * fade);
    for (std::size_t spiral = 0; spiral < kSpiralCount; ++spiral)
    {
        const std::size_t firstVertex = m_Vertices.size();
        const float phase = DirectX::XM_2PI * static_cast<float>(spiral) / static_cast<float>(kSpiralCount) - m_ShotSeconds * 9.0f;
        const float turnRate = DirectX::XM_2PI / kSpiralPitch;
        for (std::size_t section = 0; section < kSpiralSectionCount; ++section)
        {
            const float ratio = static_cast<float>(section) / static_cast<float>(kSpiralSectionCount - 1);
            const float distance = length * ratio;
            const float angle = phase + turnRate * distance;
            const Vector3 around = right * std::cos(angle) + up * std::sin(angle);
            // 根元は砲口から広がる。
            const float spread = spiralRadius * std::min(1.0f, distance / m_Settings.GlowRadius);
            const Vector3 center = m_StartPoint + direction * distance + around * spread;
            Vector3 tangent = direction + (up * std::cos(angle) - right * std::sin(angle)) * (turnRate * spread);
            tangent.Normalize();
            // 筋の太さをゆっくり変え、筆で払ったような強弱を付ける。
            const float width = 0.05f + 0.04f * std::sin(distance * 1.3f + static_cast<float>(spiral) * 2.0f);
            AddEdgePair(center, GetSide(center, tangent) * width, ratio, color);
        }
        EndStrip(firstVertex);
    }
}

void LucianDroneBeam::AddGlow(const Vector3& center, float radius, const Color& color)
{
    const Vector3 right = GetSide(center, Vector3::Up);
    Vector3 up = right.Cross(m_CameraPosition - center);
    up.Normalize();
    const std::size_t firstVertex = m_Vertices.size();
    AddEdgePair(center - right * radius, up * radius, 0.0f, color);
    AddEdgePair(center + right * radius, up * radius, 1.0f, color);
    EndStrip(firstVertex);
}

void LucianDroneBeam::AddStreak(const Vector3& start, const Vector3& end, float radius, const Color& color)
{
    Vector3 direction = end - start;
    if (direction.LengthSquared() <= 1.0e-6f) return;

    direction.Normalize();
    const std::size_t firstVertex = m_Vertices.size();
    AddEdgePair(start, GetSide(start, direction) * radius, 0.0f, color);
    AddEdgePair(end, GetSide(end, direction) * radius, 1.0f, color);
    EndStrip(firstVertex);
}

// 円い光の画像を中央で切って引き伸ばす。両端は半円、途中は幅方向の柔らかい光になる。
void LucianDroneBeam::AddBeamLayer(float radius, const Color& color)
{
    Vector3 direction = m_EndPoint - m_StartPoint;
    const float length = direction.Length();
    if (length <= 1.0e-3f) return;

    direction /= length;
    const float cap = std::min(radius, length * 0.5f);
    const std::size_t firstVertex = m_Vertices.size();
    for (std::size_t section = 0; section < kBeamSectionCount; ++section)
    {
        float distance = 0.0f;
        float textureU = 0.0f;
        if (section == kBeamSectionCount - 1)
        {
            distance = length;
            textureU = 1.0f;
        }
        else if (section > 0)
        {
            const float ratio = static_cast<float>(section - 1) / static_cast<float>(kBeamSectionCount - 3);
            distance = std::lerp(cap, length - cap, ratio);
            textureU = 0.5f;
        }
        // 太さの波を先端へ流し、勢いを見せる。
        const float wave = 1.0f + 0.10f * std::sin(distance * 1.1f - m_ShotSeconds * 70.0f) + 0.06f * std::sin(distance * 2.7f - m_ShotSeconds * 110.0f);
        const Vector3 center = m_StartPoint + direction * distance;
        AddEdgePair(center, GetSide(center, direction) * (radius * wave), textureU, color);
    }
    EndStrip(firstVertex);
}

void LucianDroneBeam::AddEdgePair(const Vector3& center, const Vector3& side, float textureU, const Color& color)
{
    Vertex3D vertex{};
    vertex.Color = color;
    vertex.Position = center - side;
    vertex.Uv = {textureU, 0.0f};
    m_Vertices.push_back(vertex);
    vertex.Position = center + side;
    vertex.Uv = {textureU, 1.0f};
    m_Vertices.push_back(vertex);
}

void LucianDroneBeam::EndStrip(std::size_t firstVertex)
{
    TrailDrawRange range;
    range.Start = firstVertex;
    range.Count = m_Vertices.size() - firstVertex;
    range.Image = m_Texture.get();
    range.IsAdditive = true;
    m_Ranges.push_back(range);
}

Vector3 LucianDroneBeam::GetSide(const Vector3& center, const Vector3& direction) const
{
    // 真正面から見て幅の向きが決まらないときは、上方向か右方向から決める。
    Vector3 side = direction.Cross(m_CameraPosition - center);
    if (side.LengthSquared() <= 1.0e-6f)
    {
        side = direction.Cross(Vector3::Up);
    }
    if (side.LengthSquared() <= 1.0e-6f)
    {
        side = Vector3::Right;
    }
    side.Normalize();
    return side;
}
