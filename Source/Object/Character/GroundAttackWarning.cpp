#include "Object/Character/GroundAttackWarning.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Material/ColorSpace.h"

#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kCircleTexturePath = "assets/texture/ground_indicator.png";
    // 512px の素材から透明な外周を除き、見える輪を攻撃半径に合わせる。
    constexpr float kCircleUvInset = 22.0f / 512.0f;
    constexpr float kCircleUvSize = 1.0f - 2.0f * kCircleUvInset;
    // 地面との Z ファイティングを避ける。
    constexpr float kSurfaceOffset = 0.012f;
}

GroundAttackWarning::GroundAttackWarning(ObjectManager& objects)
    : m_Objects(objects)
{
    Hide();
}

bool GroundAttackWarning::Initialize(std::weak_ptr<ObjectBase> owner, std::string& error)
{
    if (owner.expired())
    {
        error = "Ground attack warning requires a live owner.";
        return false;
    }
    if (!SpriteBase::Initialize(kCircleTexturePath, error)) return false;

    SetUV({kCircleUvInset, kCircleUvInset}, {kCircleUvSize, kCircleUvSize});
    m_Owner = std::move(owner);
    Hide();
    return true;
}

void GroundAttackWarning::Show(const Vector3& center, float radius, float progress, const Color& tint)
{
    const float diameter = radius * 2.0f;
    // 半径は変えず、蓄電が進むほど輪を濃くする。
    const float opacity = tint.w * std::sqrt(std::clamp(progress, 0.0f, 1.0f));
    if (!SetSize({diameter, diameter}) || !SetColor(ColorSpace::SrgbToLinear({tint.x, tint.y, tint.z, opacity})))
    {
        Hide();
        return;
    }
    GetTransform().SetPosition(center + Vector3::Up * kSurfaceOffset);
    SetVisible(true);
}

void GroundAttackWarning::Update(float deltaTime)
{
    const std::shared_ptr<ObjectBase> owner = m_Owner.lock();
    if (!owner || owner->IsDestroyRequested())
    {
        m_Objects.Remove(*this);
        return;
    }
    SpriteBase::Update(deltaTime);
}

void GroundAttackWarning::Draw()
{
    const std::shared_ptr<ObjectBase> owner = m_Owner.lock();
    if (!owner || !owner->IsActive()) return;

    const Matrix groundPlane = Matrix::CreateRotationX(DirectX::XM_PIDIV2);
    const Matrix translation = Matrix::CreateTranslation(GetTransform().GetPosition());
    DrawQuad(groundPlane * translation);
}
