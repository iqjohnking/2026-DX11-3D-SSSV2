#include "Object/Sprite/SpriteBase.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

bool SpriteBase::Initialize(const std::string& texturePath, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const std::shared_ptr<const Texture> texture = resources->LoadTexture(texturePath, error);
    return texture && Initialize(texture, error);
}

bool SpriteBase::Initialize(const std::shared_ptr<const Texture>& texture, std::string& error, const std::string& pixelShaderPath)
{
    return m_Sprite.Initialize(texture, error, pixelShaderPath.empty() ? GetDefaultPixelShaderPath() : pixelShaderPath);
}

void SpriteBase::Update(float deltaTime)
{
    m_Sprite.Update(deltaTime);
}

void SpriteBase::DrawQuad(const Matrix& world)
{
    if (!IsActive()) return;
    m_Sprite.DrawQuad(world);
}
