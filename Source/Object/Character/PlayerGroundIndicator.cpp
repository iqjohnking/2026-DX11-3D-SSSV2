#include "Object/Character/PlayerGroundIndicator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"

#include "File/JsonData.h"

#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Texture.h"

#include "Object/Character/CharacterBase.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kSettingsPath = "assets/settings/ground_indicator.json";
}

// ===== 設定の読み込み =====

// 全 14 項目を読み、欠けた項目・未知の項目・範囲外の値は、ファイル名と項目名付きの錯誤にする。
// 項目ごとに一行ずつ読むため長いが、処理は読み込みと検査だけ。
bool LoadGroundIndicatorSettings(PlayerGroundIndicatorSettings& outSettings, std::string& error)
{
    try
    {
        const std::string context = kSettingsPath;
        const nlohmann::json document = JsonData::LoadAsset(kSettingsPath);
        JsonData::RequireFormatVersion(document, 2, context);
        JsonData::CheckKeys(document, {"formatVersion", "texture", "diameter", "surfaceOffset", "rotationRadiansPerSecond",
            "searchDepth", "surfaceTolerance", "minimumVisibleHeight", "fadeInSeconds", "fadeOutSeconds", "color",
            "jumpAppearSeconds", "jumpLifetimeSeconds", "jumpStartDiameter", "jumpEndDiameter"}, true, context);
        PlayerGroundIndicatorSettings settings;
        JsonData::Read(document, "texture", settings.TexturePath, context);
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
        if (settings.TexturePath.empty())
        {
            JsonData::Fail(context + ".texture", "must not be empty.");
        }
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

// ===== 生成と初期化 =====

// ===== 準備 =====

PlayerGroundIndicator::PlayerGroundIndicator(
    const std::shared_ptr<CharacterBase>& character,
    const CollisionSystem& collision)
    : m_Character(character), m_Collision(collision)
{
}

// 場面の読み込み中に貼図だけを先に読むための入口。オブジェクトを作る前に呼ぶので static。
std::shared_ptr<const Texture> PlayerGroundIndicator::LoadCircleTexture(std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return nullptr;
    }
    PlayerGroundIndicatorSettings settings;
    if (!LoadGroundIndicatorSettings(settings, error)) return nullptr;

    return resources->LoadTexture(settings.TexturePath, error, TextureSamplingMode::ColorSRGB);
}

bool PlayerGroundIndicator::Initialize(const std::shared_ptr<const Texture>& texture, std::string& error)
{
    if (!LoadGroundIndicatorSettings(m_Settings, error)) return false;

    if (!texture || !SpriteBase::Initialize(texture, error))
    {
        return false;
    }
    SetSize({m_Settings.Diameter, m_Settings.Diameter});
    SetColor(ColorSpace::SrgbToLinear(m_Settings.Color));
    SetVisible(false);
    m_IsShown = false;
    m_Opacity = 0.0f;
    return true;
}

// ===== 毎フレーム =====

void PlayerGroundIndicator::Update(float deltaTime)
{
    SpriteBase::Update(deltaTime);
    m_IsSurfacePresent = false;
    // 主役がいない・死亡中は表示しない。
    const std::shared_ptr<CharacterBase> character = m_Character.lock();
    if (!character || !character->IsAlive())
    {
        SetVisible(false);
        m_IsShown = false;
        m_Opacity = 0.0f;
        return;
    }

    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    const CharacterMovementComponent& movement = character->GetMovement();
    // 足元の地面を探す。
    const Vector3 position = character->GetTransform().GetPosition();
    EnvironmentSurfaceQuery::SurfaceHit hit;
    const StageCollisionData& collision = m_Collision.CollectStageCollision();
    // 頭上の足場を除き、歩行可否に関係なく足元から下へ最初に当たる面へ表示する。
    m_IsSurfacePresent = EnvironmentSurfaceQuery::CastDown(
        collision,
        position,
        position.y + m_Settings.SurfaceTolerance,
        position.y - m_Settings.SearchDepth,
        hit);
    // 一定の高さを超えたら表示を始め、着地するか地面が無くなるまで維持する。出入りはフェードで切り替える。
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
    // 見つけた面の上に少し浮かせて置き、一定速度で回す。
    SetVisible(m_IsSurfacePresent && m_Opacity > 0.0f);
    if (m_IsSurfacePresent)
    {
        m_SurfaceNormal = hit.Normal;
        GetTransform().SetPosition(hit.Position + hit.Normal * m_Settings.SurfaceOffset);
    }
    m_Angle = std::remainder(m_Angle + m_Settings.RotationRadiansPerSecond * safeDeltaTime, DirectX::XM_2PI);
}

// 斜面でも面に沿うよう、法線から向きの行列を作って傾ける。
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
        SetColor(ColorSpace::SrgbToLinear({m_Settings.Color.x, m_Settings.Color.y, m_Settings.Color.z, m_Settings.Color.w * m_Opacity}));
        DrawQuad(Matrix::CreateRotationZ(m_Angle) * surface);
    }
}
