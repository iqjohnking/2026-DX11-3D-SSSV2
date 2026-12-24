#include "Object/Character/PlayerGroundIndicator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"

#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Texture.h"

#include "Object/Character/CharacterBase.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

PlayerGroundIndicator::PlayerGroundIndicator(
    const std::shared_ptr<CharacterBase>& character)
    : m_Character(character)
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
    if (!GroundIndicatorSettingsLoader::Load(settings, error)) return nullptr;

    return resources->LoadTexture(settings.TexturePath, error, TextureSamplingMode::ColorSRGB);
}

bool PlayerGroundIndicator::Initialize(const std::shared_ptr<const Texture>& texture, std::string& error)
{
    if (!GroundIndicatorSettingsLoader::Load(m_Settings, error)) return false;

    if (!texture || !SpriteBase::Initialize(texture, error))
    {
        return false;
    }
    GetSprite().SetSize({m_Settings.Diameter, m_Settings.Diameter});
    GetSprite().SetColor(ColorSpace::SrgbToLinear(m_Settings.Color));
    GetSprite().SetVisible(false);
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
        GetSprite().SetVisible(false);
        m_IsShown = false;
        m_Opacity = 0.0f;
        return;
    }

    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    const CharacterMovementComponent& movement = character->GetMovement();
    // 足元の地面を探す。
    const Vector3 position = character->GetWorldPosition();
    EnvironmentSurfaceQuery::SurfaceHit hit;
    const StageCollisionData& collision = CollisionSystem::GetInstance()->CollectStageCollision();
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
    GetSprite().SetVisible(m_IsSurfacePresent && m_Opacity > 0.0f);
    if (m_IsSurfacePresent)
    {
        m_SurfaceNormal = hit.Normal;
        SetWorldPosition(hit.Position + hit.Normal * m_Settings.SurfaceOffset);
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
        const Vector3 position = GetWorldPosition();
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
        GetSprite().SetColor(ColorSpace::SrgbToLinear({m_Settings.Color.x, m_Settings.Color.y, m_Settings.Color.z, m_Settings.Color.w * m_Opacity}));
        DrawQuad(Matrix::CreateRotationZ(m_Angle) * surface);
    }
}
