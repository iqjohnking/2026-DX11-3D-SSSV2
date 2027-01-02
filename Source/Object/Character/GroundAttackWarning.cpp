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
        std::string FillTexturePath;
        // 溜めの進みを示す内側の円の色と不透明度。
        Color FillColor{1.0f, 1.0f, 1.0f, 1.0f};
        float VerticalReach = 0.0f;
    };

    bool LoadGroundAttackWarningSettings(GroundAttackWarningSettings& outSettings, std::string& error)
    {
        try
        {
            const std::string context = "assets/settings/ground_attack_warning.json";
            const nlohmann::json document = JsonData::LoadAsset("assets/settings/ground_attack_warning.json");
            JsonData::RequireFormatVersion(document, 1, context);
            JsonData::CheckKeys(document, {"formatVersion", "texture", "fillTexture", "fillColor", "verticalReach"}, true, context);
            GroundAttackWarningSettings settings;
            JsonData::Read(document, "texture", settings.TexturePath, context);
            JsonData::Read(document, "fillTexture", settings.FillTexturePath, context);
            JsonData::ReadColor01(document, "fillColor", settings.FillColor, context);
            JsonData::ReadPositive(document, "verticalReach", settings.VerticalReach, context);
            if (settings.TexturePath.empty())
            {
                JsonData::Fail(context + ".texture", "must not be empty.");
            }
            if (settings.FillTexturePath.empty())
            {
                JsonData::Fail(context + ".fillTexture", "must not be empty.");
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
    std::shared_ptr<const Texture> fillTexture = resources->LoadTexture(settings.FillTexturePath, error);
    if (!fillTexture)
    {
        return false;
    }

    m_Texture = std::move(texture);
    m_FillTexture = std::move(fillTexture);
    m_FillColor = ColorSpace::SrgbToLinear(settings.FillColor);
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
    if (!m_IsShown || !IsActive() || !owner || !owner->IsActive() || !m_Texture || !m_Texture->IsLoaded() ||
        !m_FillTexture || !m_FillTexture->IsLoaded()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    const std::shared_ptr<GroundDecalPass> decals = GroundDecalPass::GetInstance();
    if (!renderer || !decals) return;

    GroundDecalPass::Decal decal;
    decal.Center = GetWorldPosition();
    decal.HalfHeight = m_VerticalReach;
    HRESULT result = S_OK;
    // 内側の円を先に描き、外側の輪郭を上に残す。
    if (m_FillRadius > 0.0f)
    {
        decal.Radius = m_FillRadius;
        decal.Color = m_FillColor;
        result = decals->Draw(*renderer, *m_FillTexture, decal);
    }
    decal.Radius = m_Radius;
    decal.Color = m_Color;
    const HRESULT outerResult = decals->Draw(*renderer, *m_Texture, decal);
    if (SUCCEEDED(result))
    {
        result = outerResult;
    }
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
    if (!std::isfinite(radius) || radius <= 0.0f || !std::isfinite(progress))
    {
        Hide();
        return;
    }
    // 外側の円は攻撃範囲のまま動かさず、内側の円が攻撃の瞬間に外側へ届く。
    m_Radius = radius;
    m_FillRadius = radius * std::clamp(progress, 0.0f, 1.0f);
    m_Color = ColorSpace::SrgbToLinear(tint);
    SetWorldPosition(center);
    m_IsShown = true;
}
