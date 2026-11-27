#include "Object/Character/GroundAttackWarning.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include <Windows.h>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Passes/GroundDecalPass.h"

#include "Object/ObjectManager.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kCircleTexturePath = "assets/texture/ground_indicator.png";
    // 512px の素材から透明な外周を除き、見える輪を攻撃半径に合わせる。
    constexpr float kCircleUvInset = 22.0f / 512.0f;
    constexpr float kCircleUvSize = 1.0f - 2.0f * kCircleUvInset;
    // 中心の高さから上下この範囲の地面へ貼る。斜面の予告も切れず、敵や玩家の胴には届きにくい高さ。
    constexpr float kVerticalReach = 1.5f;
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
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const Texture> texture = resources->LoadTexture(kCircleTexturePath, error);
    if (!texture || !SpriteBase::Initialize(texture, error)) return false;

    m_Texture = std::move(texture);
    m_Owner = std::move(owner);
    Hide();
    return true;
}

void GroundAttackWarning::Show(const Vector3& center, float radius, float progress, const Color& tint)
{
    // 半径は変えず、蓄電が進むほど輪を濃くする。
    const float opacity = tint.w * std::sqrt(std::clamp(progress, 0.0f, 1.0f));
    if (!std::isfinite(radius) || radius <= 0.0f || !std::isfinite(opacity))
    {
        Hide();
        return;
    }
    m_Radius = radius;
    m_Color = ColorSpace::SrgbToLinear({tint.x, tint.y, tint.z, opacity});
    GetTransform().SetPosition(center);
    m_IsShown = true;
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
    if (!m_IsShown || !IsActive() || !owner || !owner->IsActive() || !m_Texture || !m_Texture->IsLoaded()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    GroundDecalPass::Decal decal;
    decal.Center = GetTransform().GetPosition();
    decal.Radius = m_Radius;
    decal.HalfHeight = kVerticalReach;
    decal.UvPosition = {kCircleUvInset, kCircleUvInset};
    decal.UvSize = {kCircleUvSize, kCircleUvSize};
    decal.Color = m_Color;
    const HRESULT result = GroundDecalPass::GetInstance().Draw(*renderer, *m_Texture, decal);
    // 予告が出ないまま気づかれないよう、失敗は一度だけ出力へ残す（毎フレームは出さない）。
    if (FAILED(result) && !m_IsDrawFailureReported)
    {
        m_IsDrawFailureReported = true;
        OutputDebugStringA(("Ground attack warning could not be drawn (HRESULT " +
            std::to_string(static_cast<unsigned long>(result)) + "). Check shader/GroundDecalPS.cso.\n").c_str());
    }
}
