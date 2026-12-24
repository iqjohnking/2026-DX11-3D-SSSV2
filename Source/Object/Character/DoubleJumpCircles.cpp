#include "Object/Character/DoubleJumpCircles.h"

#include <algorithm>
#include <cmath>

#include "Graphics/Material/ColorSpace.h"

#include "Object/Character/CharacterBase.h"

using namespace DirectX::SimpleMath;

DoubleJumpCircles::DoubleJumpCircles(const std::shared_ptr<CharacterBase>& character)
    : m_Character(character)
{
}

bool DoubleJumpCircles::Initialize(const std::shared_ptr<const Texture>& texture, std::string& error)
{
    if (!GroundIndicatorSettingsLoader::Load(m_Settings, error)) return false;

    if (!texture || !SpriteBase::Initialize(texture, error))
    {
        return false;
    }
    GetSprite().SetVisible(false);
    m_IsPreviousFrameDoubleJump = false;
    m_Circles.clear();
    return true;
}

void DoubleJumpCircles::Update(float deltaTime)
{
    SpriteBase::Update(deltaTime);
    // 主役がいない・死亡中は、残っている円も消す。
    const std::shared_ptr<CharacterBase> character = m_Character.lock();
    if (!character || !character->IsAlive())
    {
        GetSprite().SetVisible(false);
        m_IsPreviousFrameDoubleJump = false;
        m_Circles.clear();
        return;
    }

    // 経過時間を進め、寿命が来た円を消す。
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    for (Circle& circle : m_Circles)
    {
        circle.AgeSeconds += safeDeltaTime;
    }
    const float lifetime = m_Settings.JumpLifetimeSeconds;
    std::erase_if(m_Circles, [lifetime](const Circle& circle) { return circle.AgeSeconds >= lifetime; });
    // 移動の更新が止まったフレームでは踏み切りのフラグが残るため、立ち上がりの一回だけ円を足す。
    const CharacterMovementComponent& movement = character->GetMovement();
    const bool isDoubleJump = movement.HasDoubleJumpedThisFrame();
    if (isDoubleJump && !m_IsPreviousFrameDoubleJump)
    {
        Transform local;
        local.SetPosition(Vector3::Transform(movement.GetJumpStartPosition(), GetWorldMatrix().Invert()));
        local.SetRotation({DirectX::XM_PIDIV2, 0.0f, 0.0f});
        m_Circles.push_back({local});
    }
    m_IsPreviousFrameDoubleJump = isDoubleJump;
    GetSprite().SetVisible(!m_Circles.empty());
}

Vector3 DoubleJumpCircles::GetRenderSortPosition() const
{
    if (m_Circles.empty()) return GetWorldPosition();
    return Vector3::Transform(m_Circles.back().LocalTransform.GetPosition(), GetWorldMatrix());
}

void DoubleJumpCircles::Draw()
{
    // 更新後の衝突で死亡した場合も、そのフレームから描かない。
    const std::shared_ptr<CharacterBase> character = m_Character.lock();
    if (!character || !character->IsAlive())
    {
        return;
    }

    const Matrix world = GetWorldMatrix();
    // 出現時間で濃くなり、その後は広がりながら薄くなる。
    for (const Circle& circle : m_Circles)
    {
        const float progress = std::clamp(circle.AgeSeconds / m_Settings.JumpLifetimeSeconds, 0.0f, 1.0f);
        const float expansion = 1.0f - (1.0f - progress) * (1.0f - progress);
        const float diameter = m_Settings.JumpStartDiameter + (m_Settings.JumpEndDiameter - m_Settings.JumpStartDiameter) * expansion;
        const float opacity = (circle.AgeSeconds < m_Settings.JumpAppearSeconds) ? circle.AgeSeconds / m_Settings.JumpAppearSeconds :
            (m_Settings.JumpLifetimeSeconds - circle.AgeSeconds) / (m_Settings.JumpLifetimeSeconds - m_Settings.JumpAppearSeconds);
        GetSprite().SetSize({diameter, diameter});
        GetSprite().SetColor(ColorSpace::SrgbToLinear({m_Settings.Color.x, m_Settings.Color.y, m_Settings.Color.z, m_Settings.Color.w * opacity}));
        DrawQuad(Transform::ComposeMatrix(circle.LocalTransform.GetMatrix(), world));
    }
}
