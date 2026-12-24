#include "UI/Elements/BackgroundUI.h"

#include <memory>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Texture.h"
#include "Resource/ResourceManager.h"

bool BackgroundUI::Initialize(const std::string& texturePath, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const std::shared_ptr<const Texture> texture = resources->LoadTexture(texturePath, error);
    if (!texture || !m_Sprite.Initialize(texture, error)) return false;

    m_Sprite.SetPivot({0.0f, 0.0f});
    m_AspectRatio = static_cast<float>(texture->GetWidth()) / static_cast<float>(texture->GetHeight());
    return true;
}

void BackgroundUI::Draw(Renderer& renderer)
{
    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    if (!m_Sprite.SetSize({width, height})) return;
    m_Sprite.SetPosition({0.0f, 0.0f});
    m_Sprite.SetColor({0.0f, 0.0f, 0.0f, 1.0f});
    m_Sprite.Draw();

    if (!m_Sprite.FitToViewport(width, height, m_AspectRatio)) return;
    m_Sprite.SetColor({1.0f, 1.0f, 1.0f, 1.0f});
    m_Sprite.Draw();
}
