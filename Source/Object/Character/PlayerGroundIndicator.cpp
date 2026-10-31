#include "Object/Character/PlayerGroundIndicator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"

#include "File/JsonData.h"

#include "Graphics/Material/Texture.h"

#include "Object/Character/CharacterBase.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kSettingsPath = "assets/settings/ground_indicator.json";
    // 生成する円形画像の一辺の画素数。
    constexpr std::uint32_t kTextureSize = 512;

    bool LoadSettings(PlayerGroundIndicatorSettings& outSettings, std::string& error)
    {
        try
        {
            const std::string context = kSettingsPath;
            const nlohmann::json document = JsonData::LoadAsset(kSettingsPath);
            JsonData::RequireFormatVersion(document, 1, context);
            JsonData::CheckKeys(document, {"formatVersion", "diameter", "surfaceOffset", "rotationRadiansPerSecond",
                "searchDepth", "surfaceTolerance", "minimumVisibleHeight", "fadeInSeconds", "fadeOutSeconds", "color",
                "jumpAppearSeconds", "jumpLifetimeSeconds", "jumpStartDiameter", "jumpEndDiameter"}, true, context);
            PlayerGroundIndicatorSettings settings;
            JsonData::Read(document, "diameter", settings.Diameter, context);
            JsonData::Read(document, "surfaceOffset", settings.SurfaceOffset, context);
            JsonData::Read(document, "rotationRadiansPerSecond", settings.RotationRadiansPerSecond, context);
            JsonData::Read(document, "searchDepth", settings.SearchDepth, context);
            JsonData::Read(document, "surfaceTolerance", settings.SurfaceTolerance, context);
            JsonData::Read(document, "minimumVisibleHeight", settings.MinimumVisibleHeight, context);
            JsonData::Read(document, "fadeInSeconds", settings.FadeInSeconds, context);
            JsonData::Read(document, "fadeOutSeconds", settings.FadeOutSeconds, context);
            JsonData::Read(document, "color", settings.Color, context);
            JsonData::Read(document, "jumpAppearSeconds", settings.JumpAppearSeconds, context);
            JsonData::Read(document, "jumpLifetimeSeconds", settings.JumpLifetimeSeconds, context);
            JsonData::Read(document, "jumpStartDiameter", settings.JumpStartDiameter, context);
            JsonData::Read(document, "jumpEndDiameter", settings.JumpEndDiameter, context);
            // 時間は除数に使うため正の値に限る。
            if (settings.Diameter <= 0.0f || settings.SearchDepth <= 0.0f || settings.SurfaceTolerance < 0.0f ||
                settings.FadeInSeconds <= 0.0f || settings.FadeOutSeconds <= 0.0f || settings.JumpAppearSeconds <= 0.0f ||
                settings.JumpLifetimeSeconds <= settings.JumpAppearSeconds || settings.JumpStartDiameter <= 0.0f ||
                settings.JumpEndDiameter <= 0.0f)
            {
                JsonData::Fail(context, "sizes and times must be positive, and the jump lifetime must exceed its appear time.");
            }
            outSettings = settings;
            return true;
        }
        catch (const std::exception& exception)
        {
            error = exception.what();
            return false;
        }
    }

    float DistanceToLine(const Vector2& point, const Vector2& start, const Vector2& end)
    {
        const Vector2 edge = end - start;
        const float t = std::clamp((point - start).Dot(edge) / edge.LengthSquared(), 0.0f, 1.0f);
        return (point - start - edge * t).Length();
    }

    // 角度（ラジアン）と半径から、円の中心を原点とする位置を求める。
    Vector2 Polar(float radius, float angle)
    {
        return Vector2(std::cos(angle), std::sin(angle)) * radius;
    }

    // 二重円・六芒星・周囲の刻印を一度だけ画像化する。透明な中央は足元を隠さない。
    TextureSource BuildCircleTexture()
    {
        TextureSource source;
        source.Type = TextureSource::Kind::RgbaPixels;
        source.Name = "Player ground magic circle";
        source.Width = source.Height = kTextureSize;
        source.Bytes.resize(static_cast<std::size_t>(kTextureSize) * kTextureSize * 4);
        std::vector<std::pair<Vector2, Vector2>> lines;
        for (int i = 0; i < 6; ++i)
        {
            const float angle = DirectX::XM_2PI * static_cast<float>(i) / 6.0f;
            lines.emplace_back(Polar(0.59f, angle), Polar(0.59f, angle + DirectX::XM_2PI / 3.0f));
        }
        for (int i = 0; i < 24; ++i)
        {
            const float angle = DirectX::XM_2PI * static_cast<float>(i) / 24.0f;
            const Vector2 radial = Polar(1.0f, angle);
            const Vector2 tangent(-radial.y, radial.x);
            const Vector2 center = radial * 0.71f;
            lines.emplace_back(center - radial * 0.035f, center + radial * 0.035f);
            lines.emplace_back(center, center + tangent * 0.024f + radial * 0.02f);
            if (i % 2 == 0)
            {
                lines.emplace_back(center, center - tangent * 0.024f + radial * 0.02f);
            }
            if (i % 3 == 0)
            {
                lines.emplace_back(center - tangent * 0.024f, center + tangent * 0.024f);
            }
        }
        for (std::uint32_t y = 0; y < kTextureSize; ++y)
        {
            for (std::uint32_t x = 0; x < kTextureSize; ++x)
            {
                const Vector2 point(
                    (static_cast<float>(x) + 0.5f) * 2.0f / kTextureSize - 1.0f,
                    (static_cast<float>(y) + 0.5f) * 2.0f / kTextureSize - 1.0f);
                const float radius = point.Length();
                float distance = std::min({std::abs(radius - 0.9f), std::abs(radius - 0.83f),
                                           std::abs(radius - 0.62f)});
                for (const auto& [start, end] : lines)
                    distance = std::min(distance, DistanceToLine(point, start, end));
                const float line = std::clamp((0.009f - distance) / 0.004f, 0.0f, 1.0f);
                const float glow = 0.22f * std::exp(-distance * distance / 0.0004f);
                const float alpha = std::min(line + glow, 1.0f);
                const std::size_t index = (static_cast<std::size_t>(y) * kTextureSize + x) * 4;
                source.Bytes[index] = source.Bytes[index + 1] = source.Bytes[index + 2] = 255;
                source.Bytes[index + 3] = static_cast<unsigned char>(alpha * 255.0f + 0.5f);
            }
        }
        return source;
    }
}

PlayerGroundIndicator::PlayerGroundIndicator(
    const std::shared_ptr<CharacterBase>& character,
    const CollisionSystem& collision)
    : m_Character(character), m_Collision(collision)
{
}

bool PlayerGroundIndicator::Initialize(std::string& error)
{
    if (!LoadSettings(m_Settings, error)) return false;

    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->Load(BuildCircleTexture(), error) || !SpriteBase::Initialize(texture, error))
    {
        return false;
    }
    SetSize({m_Settings.Diameter, m_Settings.Diameter});
    SetColor(m_Settings.Color);
    SetVisible(false);
    m_IsShown = false;
    m_Opacity = 0.0f;
    m_IsPreviousFrameDoubleJump = false;
    m_JumpCircles.clear();
    return true;
}

void PlayerGroundIndicator::Update(float deltaTime)
{
    SpriteBase::Update(deltaTime);
    m_IsSurfacePresent = false;
    const std::shared_ptr<CharacterBase> character = m_Character.lock();
    if (!character || !character->IsAlive())
    {
        SetVisible(false);
        m_IsShown = false;
        m_Opacity = 0.0f;
        m_IsPreviousFrameDoubleJump = false;
        m_JumpCircles.clear();
        return;
    }

    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    for (PlayerGroundIndicator::JumpCircle& circle : m_JumpCircles) circle.AgeSeconds += safeDeltaTime;
    const float lifetime = m_Settings.JumpLifetimeSeconds;
    std::erase_if(m_JumpCircles, [lifetime](const JumpCircle& circle) { return circle.AgeSeconds >= lifetime; });
    const CharacterMovementComponent& movement = character->GetMovement();
    const bool isDoubleJump = movement.HasDoubleJumpedThisFrame();
    if (isDoubleJump && !m_IsPreviousFrameDoubleJump)
    {
        m_JumpCircles.push_back({movement.GetJumpStartPosition()});
    }
    m_IsPreviousFrameDoubleJump = isDoubleJump;

    const Vector3 position = character->GetTransform().GetPosition();
    EnvironmentSurfaceQuery::SurfaceHit hit;
    const StageCollisionData collision = m_Collision.CollectStageCollision();
    // 頭上の足場を除き、歩行可否に関係なく足元以下の最も高い面へ表示する。
    m_IsSurfacePresent = EnvironmentSurfaceQuery::FindSurface(
        collision,
        position,
        position.y - m_Settings.SearchDepth,
        position.y + m_Settings.SurfaceTolerance,
        hit);
    if (movement.IsGrounded() || !m_IsSurfacePresent)
    {
        m_IsShown = false;
    }
    else if (!m_IsShown && position.y - hit.Position.y >= m_Settings.MinimumVisibleHeight)
    {
        m_IsShown = true;
    }
    if (m_IsShown)
    {
        m_Opacity = std::min(1.0f, m_Opacity + safeDeltaTime / m_Settings.FadeInSeconds);
    }
    else
    {
        m_Opacity = std::max(0.0f, m_Opacity - safeDeltaTime / m_Settings.FadeOutSeconds);
    }
    SetVisible((m_IsSurfacePresent && m_Opacity > 0.0f) || !m_JumpCircles.empty());
    if (m_IsSurfacePresent)
    {
        m_SurfaceNormal = hit.Normal;
        GetTransform().SetPosition(hit.Position + hit.Normal * m_Settings.SurfaceOffset);
    }
    m_Angle = std::remainder(m_Angle + m_Settings.RotationRadiansPerSecond * safeDeltaTime, DirectX::XM_2PI);
}

void PlayerGroundIndicator::Draw()
{
    const std::shared_ptr<CharacterBase> character = m_Character.lock();
    if (!character || !character->IsAlive())
    {
        return;
    }

    if (m_IsSurfacePresent && m_Opacity > 0.0f)
    {
        // Sprite の XY 平面を地面の接平面へ向ける。人物の旋回では魔法陣を回さない。
        Vector3 right = Vector3::UnitX - m_SurfaceNormal * m_SurfaceNormal.x;
        if (right.LengthSquared() < 1.0e-6f)
        {
            right = Vector3::UnitZ - m_SurfaceNormal * m_SurfaceNormal.z;
        }
        right.Normalize();
        const Vector3 down = m_SurfaceNormal.Cross(right);
        const Vector3 position = GetTransform().GetPosition();
        const Matrix surface(
            right.x,
            right.y,
            right.z,
            0.0f,
            down.x,
            down.y,
            down.z,
            0.0f,
            m_SurfaceNormal.x,
            m_SurfaceNormal.y,
            m_SurfaceNormal.z,
            0.0f,
            position.x,
            position.y,
            position.z,
            1.0f);
        SetSize({m_Settings.Diameter, m_Settings.Diameter});
        SetColor({m_Settings.Color.x, m_Settings.Color.y, m_Settings.Color.z, m_Settings.Color.w * m_Opacity});
        SetVisible(true);
        DrawQuad(Matrix::CreateRotationZ(m_Angle) * surface);
    }
    for (const PlayerGroundIndicator::JumpCircle& circle : m_JumpCircles)
    {
        const float progress = std::clamp(circle.AgeSeconds / m_Settings.JumpLifetimeSeconds, 0.0f, 1.0f);
        const float expansion = 1.0f - (1.0f - progress) * (1.0f - progress);
        const float diameter = m_Settings.JumpStartDiameter + (m_Settings.JumpEndDiameter - m_Settings.JumpStartDiameter) * expansion;
        const float opacity = (circle.AgeSeconds < m_Settings.JumpAppearSeconds) ? circle.AgeSeconds / m_Settings.JumpAppearSeconds :
            (m_Settings.JumpLifetimeSeconds - circle.AgeSeconds) / (m_Settings.JumpLifetimeSeconds - m_Settings.JumpAppearSeconds);
        SetSize({diameter, diameter});
        SetColor({m_Settings.Color.x, m_Settings.Color.y, m_Settings.Color.z, m_Settings.Color.w * opacity});
        SetVisible(true);
        // 出現時のワールド座標と高さを保存し、地面にも人物にも追従させない。
        DrawQuad(Matrix::CreateRotationX(DirectX::XM_PIDIV2) * Matrix::CreateTranslation(circle.Position));
    }
    SetSize({m_Settings.Diameter, m_Settings.Diameter});
    SetColor(m_Settings.Color);
    SetVisible((m_IsSurfacePresent && m_Opacity > 0.0f) || !m_JumpCircles.empty());
}
