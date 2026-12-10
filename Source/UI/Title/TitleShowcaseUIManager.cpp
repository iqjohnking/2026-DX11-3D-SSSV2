#include "UI/Title/TitleShowcaseUIManager.h"

#include <algorithm>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Texture.h"
#include "Object/ObjectManager.h"
#include "Resource/ResourceManager.h"
#include "UI/Elements/GamepadIcons.h"
#include "UI/Elements/SpriteUI.h"
#include "UI/UiTextData.h"

using DirectX::SimpleMath::Color;

// ===== 準備 =====

bool TitleShowcaseUIManager::Initialize(const std::string& overlayTexture, float openingFadeInSeconds, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    if (!resources || !renderer || !objects)
    {
        error = "Title UI resources, renderer or object manager are unavailable.";
        return false;
    }

    const std::shared_ptr<const Texture> texture = resources->LoadTexture(overlayTexture, error);
    if (!texture) return false;

    const std::shared_ptr<SpriteUI> overlay = std::make_shared<SpriteUI>();
    if (!overlay->Initialize(texture, error) || !overlay->SetPivot({0.0f, 0.0f})) return false;

    m_OverlayAspectRatio = static_cast<float>(texture->GetWidth()) / static_cast<float>(texture->GetHeight());
    if (!overlay->FitToViewport(static_cast<float>(renderer->GetWidth()), static_cast<float>(renderer->GetHeight()), m_OverlayAspectRatio))
    {
        error = "Title overlay size is invalid.";
        return false;
    }
    if (!m_OpeningOverlay.Initialize(error)) return false;

    // タイトル画像は UI レイヤーで、暗幕と案内より先に描く。
    objects->Add(overlay);
    m_TitleOverlay = overlay;
    m_OpeningFadeInSeconds = openingFadeInSeconds;
    m_OpeningElapsedSeconds = 0.0f;
    return true;
}

// ===== 毎フレーム =====

void TitleShowcaseUIManager::Update(float realDeltaTime)
{
    m_OpeningElapsedSeconds = std::min(m_OpeningElapsedSeconds + realDeltaTime, m_OpeningFadeInSeconds);
    const std::shared_ptr<SpriteUI> overlay = m_TitleOverlay.lock();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (overlay && renderer)
    {
        overlay->FitToViewport(static_cast<float>(renderer->GetWidth()), static_cast<float>(renderer->GetHeight()), m_OverlayAspectRatio);
    }
}

void TitleShowcaseUIManager::Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts)
{
    float visibility = 1.0f;
    if (m_OpeningElapsedSeconds < m_OpeningFadeInSeconds)
    {
        // 操作案内と暗幕は同じ進み具合で切り替える。
        const float progress = m_OpeningElapsedSeconds / m_OpeningFadeInSeconds;
        visibility = progress * progress * (3.0f - 2.0f * progress);
        const float width = static_cast<float>(renderer.GetWidth());
        const float height = static_cast<float>(renderer.GetHeight());
        m_OpeningOverlay.Begin();
        m_OpeningOverlay.AddRect(0.0f, 0.0f, width, height, Color(0.0f, 0.0f, 0.0f, 1.0f - visibility));
        m_OpeningOverlay.Draw(renderer);
    }
    icons.DrawInputScreenPrompt(renderer, texts, UiTextId::PromptStart, visibility);
}
