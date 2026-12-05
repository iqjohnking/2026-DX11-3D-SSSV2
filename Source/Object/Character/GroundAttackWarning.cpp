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

#include "File/JsonData.h"

#include "Object/ObjectManager.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 全敵人で共通の外観。範囲の大きさ・色・出す時機は各敵人の攻撃設定が決める。
    struct GroundAttackWarningSettings
    {
        std::string TexturePath;
        float VerticalReach = 0.0f;
    };

    bool LoadGroundAttackWarningSettings(GroundAttackWarningSettings& outSettings, std::string& error)
    {
        try
        {
            const std::string context = "assets/settings/attack_warning.json";
            const nlohmann::json document = JsonData::LoadAsset("assets/settings/attack_warning.json");
            JsonData::RequireFormatVersion(document, 1, context);
            JsonData::CheckKeys(document, {"formatVersion", "texture", "verticalReach"}, true, context);
            GroundAttackWarningSettings settings;
            JsonData::Read(document, "texture", settings.TexturePath, context);
            JsonData::ReadPositive(document, "verticalReach", settings.VerticalReach, context);
            if (settings.TexturePath.empty())
            {
                JsonData::Fail(context + ".texture", "must not be empty.");
            }
            outSettings = settings;
            error.clear();
            return true;
        }
        catch (const std::exception& exception)
        {
            error = exception.what();
            return false;
        }
    }
}

// ===== 準備 =====

GroundAttackWarning::GroundAttackWarning()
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
    GroundAttackWarningSettings settings;
    if (!LoadGroundAttackWarningSettings(settings, error)) return false;
    std::shared_ptr<const Texture> texture = resources->LoadTexture(settings.TexturePath, error);
    if (!texture)
    {
        return false;
    }

    m_Texture = std::move(texture);
    m_VerticalReach = settings.VerticalReach;
    m_Owner = std::move(owner);
    Hide();
    return true;
}

// ===== 毎フレーム =====

void GroundAttackWarning::Update(float)
{
    const std::shared_ptr<ObjectBase> owner = m_Owner.lock();
    if (!owner || owner->IsDestroyRequested())
    {
        ObjectManager::GetInstance()->Remove(*this);
    }
}

void GroundAttackWarning::Draw()
{
    const std::shared_ptr<ObjectBase> owner = m_Owner.lock();
    if (!m_IsShown || !IsActive() || !owner || !owner->IsActive() || !m_Texture || !m_Texture->IsLoaded()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    const std::shared_ptr<GroundDecalPass> decals = GroundDecalPass::GetInstance();
    if (!renderer || !decals) return;

    GroundDecalPass::Decal decal;
    decal.Center = GetTransform().GetPosition();
    decal.Radius = m_Radius;
    decal.HalfHeight = m_VerticalReach;
    decal.Color = m_Color;
    const HRESULT result = decals->Draw(*renderer, *m_Texture, decal);
    // 予告が出ないまま気づかれないよう、失敗は一度だけ出力へ残す（毎フレームは出さない）。
    if (FAILED(result) && !m_IsDrawFailureReported)
    {
        m_IsDrawFailureReported = true;
        OutputDebugStringA(("Ground attack warning could not be drawn (HRESULT " +
            std::to_string(static_cast<unsigned long>(result)) + "). Check shader/GroundDecalPS.cso.\n").c_str());
    }
}

// ===== 細部 =====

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
