#include "Object/Character/OffscreenEnemyIndicator.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

#include "Camera/Camera.h"
#include "File/JsonData.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Texture.h"
#include "Object/Character/EnemyManager.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 画面の端を越えてから、矢印が濃くなりきるまでの幅（画面の中心から端までを 1 とする）。端で急に出入りしないようにする。
    constexpr float kEdgeFadeWidth = 0.1f;
}

// ===== 準備 =====

OffscreenEnemyIndicator::OffscreenEnemyIndicator(std::weak_ptr<PlayableCharacterBase> player, const EnemyManager& enemies)
    : m_Player(std::move(player)), m_Enemies(enemies)
{
}

bool OffscreenEnemyIndicator::Initialize(std::string& error)
{
    std::string texturePath;
    float arrowSize = 0.0f;
    try
    {
        const std::string context = "assets/settings/offscreen_enemy_indicator.json";
        const nlohmann::json document = JsonData::LoadAsset("assets/settings/offscreen_enemy_indicator.json");
        JsonData::RequireFormatVersion(document, 1, context);
        JsonData::CheckKeys(document, {"formatVersion", "texture", "arrowSize", "ringRadius", "height", "maxDistance", "color"}, true, context);
        JsonData::Read(document, "texture", texturePath, context);
        JsonData::ReadPositive(document, "arrowSize", arrowSize, context);
        JsonData::ReadPositive(document, "ringRadius", m_RingRadius, context);
        JsonData::ReadNonNegative(document, "height", m_Height, context);
        JsonData::ReadPositive(document, "maxDistance", m_MaxDistance, context);
        JsonData::ReadColor01(document, "color", m_Color, context);
        if (texturePath.empty())
        {
            JsonData::Fail(context + ".texture", "must not be empty.");
        }
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const std::shared_ptr<const Texture> texture = resources->LoadTexture(texturePath, error, TextureSamplingMode::ColorSRGB);
    if (!texture || !SpriteBase::Initialize(texture, error)) return false;

    GetSprite().SetSize({arrowSize, arrowSize});
    return true;
}

// ===== 毎フレーム =====

void OffscreenEnemyIndicator::Update(float deltaTime)
{
    SpriteBase::Update(deltaTime);
    m_Arrows.clear();
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    // 主役が操作できない間（死亡・演出中）は示さない。
    if (!player || !player->IsAlive() || !player->IsInputEnabled() || !player->GetGameplayCamera()) return;

    float aspectRatio = 1.0f;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance(); renderer && renderer->GetHeight() > 0)
    {
        aspectRatio = static_cast<float>(renderer->GetWidth()) / static_cast<float>(renderer->GetHeight());
    }
    const Camera& camera = *player->GetGameplayCamera();
    const Matrix viewProjection = camera.GetViewMatrix() * camera.GetProjectionMatrix(aspectRatio);
    const Vector3 playerPosition = player->GetWorldPosition();
    for (const EnemyManager::Entry& entry : m_Enemies.GetEntries())
    {
        const CharacterBase& enemy = *entry.Enemy;
        if (enemy.IsDestroyRequested() || !enemy.IsAlive() || !player->IsEnemyOf(enemy)) continue;

        Vector3 direction = enemy.GetWorldPosition() - playerPosition;
        direction.y = 0.0f;
        const float distance = direction.Length();
        if (distance > m_MaxDistance || distance < 1.0e-4f) continue;

        // 胴の中心が画面の外にあるか。カメラの後ろなら外とみなす。
        const BoundingCapsule& capsule = enemy.GetMovement().GetCapsule();
        const Vector3 center = (capsule.StartPoint + capsule.EndPoint) * 0.5f;
        const Vector4 clip = Vector4::Transform(Vector4(center.x, center.y, center.z, 1.0f), viewProjection);
        float opacity = 1.0f;
        if (clip.w > 0.0f)
        {
            const float edge = std::max(std::abs(clip.x), std::abs(clip.y)) / clip.w;
            opacity = std::clamp((edge - 1.0f) / kEdgeFadeWidth, 0.0f, 1.0f);
        }
        if (opacity <= 0.0f) continue;

        m_Arrows.push_back({direction / distance, opacity});
    }
}

// 矢印の画像は上（UV の v=0 側）を先端にし、水平面で敵の方向へ向ける。
void OffscreenEnemyIndicator::Draw()
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (!player) return;

    const Vector3 center = player->GetWorldPosition() + Vector3::Up * m_Height;
    for (const Arrow& arrow : m_Arrows)
    {
        const Vector3& forward = arrow.Direction;
        // Sprite の局所 +Y は画像の下向き。-forward へ向けると先端が forward を指す。
        const Vector3 right{forward.z, 0.0f, -forward.x};
        const Vector3 position = center + forward * m_RingRadius;
        const Matrix world(
            right.x, right.y, right.z, 0.0f,
            -forward.x, -forward.y, -forward.z, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            position.x, position.y, position.z, 1.0f);
        GetSprite().SetColor(ColorSpace::SrgbToLinear({m_Color.x, m_Color.y, m_Color.z, m_Color.w * arrow.Opacity}));
        DrawQuad(world);
    }
}

Vector3 OffscreenEnemyIndicator::GetRenderSortPosition() const
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (!player) return GetWorldPosition();

    return player->GetWorldPosition();
}
