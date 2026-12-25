#include "Object/Character/EnemyAlertSign.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <memory>
#include <optional>

#include "Audio/SoundManager.h"
#include "File/JsonData.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Texture.h"
#include "Math/MathUtil.h"
#include "Object/Character/EnemyManager.h"
#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 速く始まり、ゆっくり止まる。
    float EaseOut(float t)
    {
        const float rest = 1.0f - t;
        return 1.0f - rest * rest;
    }

    float SmoothStep(float t)
    {
        return t * t * (3.0f - 2.0f * t);
    }
}

// ===== 準備 =====

EnemyAlertSign::EnemyAlertSign(EnemyManager& enemies)
    : m_Enemies(enemies)
{
}

bool EnemyAlertSign::Initialize(std::string& error)
{
    std::string texturePath;
    float width = 0.0f;
    float height = 0.0f;
    try
    {
        const std::string context = "assets/settings/enemy_alert_sign.json";
        const nlohmann::json document = JsonData::LoadAsset("assets/settings/enemy_alert_sign.json");
        JsonData::RequireFormatVersion(document, 1, context);
        JsonData::CheckKeys(document, {"formatVersion", "texture", "width", "height", "heightAboveHead", "squash", "stretch",
            "settleSeconds", "holdSeconds", "fadeSeconds", "allyDistance"}, true, context);
        JsonData::Read(document, "texture", texturePath, context);
        if (texturePath.empty())
        {
            JsonData::Fail(context + ".texture", "must not be empty.");
        }
        JsonData::ReadPositive(document, "width", width, context);
        JsonData::ReadPositive(document, "height", height, context);
        JsonData::ReadNonNegative(document, "heightAboveHead", m_Settings.HeightAboveHead, context);
        const auto readDeformation = [&document, &context](const char* key, Deformation& deformation)
        {
            const nlohmann::json& object = JsonData::Object(document, key, context);
            const std::string objectContext = context + "." + key;
            JsonData::CheckKeys(object, {"seconds", "widthScale", "heightScale"}, true, objectContext);
            JsonData::ReadPositive(object, "seconds", deformation.Seconds, objectContext);
            JsonData::ReadPositive(object, "widthScale", deformation.WidthScale, objectContext);
            JsonData::ReadPositive(object, "heightScale", deformation.HeightScale, objectContext);
        };
        readDeformation("squash", m_Settings.Squash);
        readDeformation("stretch", m_Settings.Stretch);
        JsonData::ReadPositive(document, "settleSeconds", m_Settings.SettleSeconds, context);
        JsonData::ReadNonNegative(document, "holdSeconds", m_Settings.HoldSeconds, context);
        JsonData::ReadPositive(document, "fadeSeconds", m_Settings.FadeSeconds, context);
        JsonData::ReadNonNegative(document, "allyDistance", m_Settings.AllyDistance, context);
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

    // 下端を固定して伸び縮みさせる。
    GetSprite().SetSize({width, height});
    GetSprite().SetPivot({0.5f, 1.0f});
    m_Enemies.SetAlertSeconds(GetTotalSeconds());
    return true;
}

// ===== 毎フレーム =====

void EnemyAlertSign::Update(float deltaTime)
{
    SpriteBase::Update(deltaTime);
    bool hasNewSign = false;
    for (const EnemyManager::Entry& entry : m_Enemies.GetEntries())
    {
        EnemyRobotBase& enemy = *entry.Enemy;
        if (CanJoin(enemy) && enemy.GetTargetMemory().ConsumeNotice())
        {
            hasNewSign = true;
        }
    }
    // 同時に何体が気付いても、音は一度だけ鳴らす。
    if (hasNewSign)
    {
        if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
        {
            sounds->PlayOneShot("EnemyAlert");
        }
    }
    // 知らされた仲間の感嘆符と音は、次のフレームに揃って始まる。
    for (const EnemyManager::Entry& entry : m_Enemies.GetEntries())
    {
        const EnemyRobotBase& enemy = *entry.Enemy;
        const EnemyTargetMemory& memory = enemy.GetTargetMemory();
        if (CanJoin(enemy) && memory.HasSeenTarget() && !memory.IsAlerting())
        {
            TellAllies(enemy);
        }
    }
}

void EnemyAlertSign::Draw()
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const Matrix& view = renderer->GetViewMatrix();
    const float totalSeconds = GetTotalSeconds();
    for (const EnemyManager::Entry& entry : m_Enemies.GetEntries())
    {
        const EnemyRobotBase& enemy = *entry.Enemy;
        if (!CanJoin(enemy) || !enemy.GetTargetMemory().IsAlerting()) continue;

        const float seconds = enemy.GetTargetMemory().GetAwareSeconds();
        const BoundingCapsule& capsule = enemy.GetMovement().GetCapsule();
        Vector3 position = enemy.GetWorldPosition();
        position.y = std::max(capsule.StartPoint.y, capsule.EndPoint.y) + capsule.Radius + m_Settings.HeightAboveHead;
        // 見下ろす視点でも潰れて見えないよう、画面の上下左右に合わせる。共通頂点は下が +Y なので、上方向を反転する。
        const Vector2 scale = GetScale(seconds);
        const Vector3 right = Vector3(view._11, view._21, view._31) * scale.x;
        const Vector3 down = Vector3(view._12, view._22, view._32) * -scale.y;
        const Matrix world(
            right.x, right.y, right.z, 0.0f,
            down.x, down.y, down.z, 0.0f,
            view._13, view._23, view._33, 0.0f,
            position.x, position.y, position.z, 1.0f);
        const float opacity = MathUtil::Clamp01((totalSeconds - seconds) / m_Settings.FadeSeconds);
        GetSprite().SetColor({1.0f, 1.0f, 1.0f, opacity});
        DrawQuad(world);
    }
}

// ===== 細部 =====

bool EnemyAlertSign::CanJoin(const EnemyRobotBase& enemy)
{
    return enemy.HasAlertSign() && enemy.IsActive() && enemy.IsAlive();
}

void EnemyAlertSign::TellAllies(const EnemyRobotBase& informer) const
{
    const EnemyTargetMemory& memory = informer.GetTargetMemory();
    const std::optional<Vector3>& targetPosition = memory.GetPosition();
    if (!targetPosition) return;

    for (const EnemyManager::Entry& entry : m_Enemies.GetEntries())
    {
        EnemyRobotBase& ally = *entry.Enemy;
        // 標的が仲間の戦闘範囲の外にいる時は、持ち場を離れさせない。
        if (&ally == &informer || !CanJoin(ally) || !ally.CanEngage(*targetPosition)) continue;

        const Vector3 offset = ally.GetWorldPosition() - informer.GetWorldPosition();
        if (std::hypot(offset.x, offset.z) <= m_Settings.AllyDistance)
        {
            ally.GetTargetMemory().Hear(memory);
        }
    }
}

float EnemyAlertSign::GetTotalSeconds() const
{
    return m_Settings.Squash.Seconds + m_Settings.Stretch.Seconds + m_Settings.SettleSeconds +
        m_Settings.HoldSeconds + m_Settings.FadeSeconds;
}

Vector2 EnemyAlertSign::GetScale(float seconds) const
{
    const Vector2 squash{m_Settings.Squash.WidthScale, m_Settings.Squash.HeightScale};
    const Vector2 stretch{m_Settings.Stretch.WidthScale, m_Settings.Stretch.HeightScale};
    if (seconds < m_Settings.Squash.Seconds)
    {
        return Vector2::Lerp(Vector2(1.0f, 0.0f), squash, EaseOut(seconds / m_Settings.Squash.Seconds));
    }
    seconds -= m_Settings.Squash.Seconds;
    if (seconds < m_Settings.Stretch.Seconds)
    {
        return Vector2::Lerp(squash, stretch, EaseOut(seconds / m_Settings.Stretch.Seconds));
    }
    seconds -= m_Settings.Stretch.Seconds;
    if (seconds < m_Settings.SettleSeconds)
    {
        return Vector2::Lerp(stretch, Vector2::One, SmoothStep(seconds / m_Settings.SettleSeconds));
    }
    return Vector2::One;
}
