#include "UI/Elements/RingGaugeUI.h"

#include <algorithm>
#include <memory>

#include "Graphics/Material/Texture.h"

#include "Resource/ResourceManager.h"

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Vector2;

namespace
{
    // 画像の半幅に対する輪の外周。RingGaugePS.hlsl の kOuterRadius と同じ値。
    constexpr float kOuterRadius = 0.96f;
}

bool RingGaugeUI::Initialize(std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    // 角度と距離の数値を格納した画像なので、色の変換をせずに読む。
    const std::shared_ptr<const Texture> gradient = resources->LoadTexture("assets/texture/ui/ring_gradient.png", error, TextureSamplingMode::Raw);
    return gradient && m_Ring.Initialize(gradient, error, "shader/RingGaugePS.cso");
}

void RingGaugeUI::Draw(const Vector2& center, float radius, float thickness, float fillRatio, const Color& color)
{
    if (radius <= 0.0f) return;

    const float size = radius * 2.0f / kOuterRadius;
    if (!m_Ring.SetSize({size, size}) || !m_Ring.SetColor(color)) return;

    m_Ring.SetShaderParameters({std::clamp(fillRatio, 0.0f, 1.0f), std::clamp(1.0f - thickness / radius, 0.0f, 1.0f)});
    m_Ring.SetWorldPosition({center.x, center.y, 0.0f});
    m_Ring.Draw();
}
