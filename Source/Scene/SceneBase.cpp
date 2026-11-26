#include "Scene/SceneBase.h"

#include <algorithm>

#include "Core/Game.h"

#include "Graphics/Device/Renderer.h"

#include "Object/ObjectManager.h"
#include "Resource/ResourceManager.h"

#include "UI/Elements/SpriteUI.h"

// 光源と Toon は関卡配置の profile から設定する。基底は追加の読み込みを行わない。
bool SceneBase::Initialize(Game& game, std::string& error)
{
    (void)game;
    error.clear();
    return true;
}

bool SceneBase::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    error.clear();
    return !cancelled.load();
}

// タイトルと結果で同じ配置・サイズ更新を使う。
bool SceneBase::InitializeBackground(const std::string& texturePath, float artworkHeightRatio, bool isOpaque, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const std::shared_ptr<const Texture> texture = resources->LoadTexture(texturePath, error);
    if (!texture) return false;

    const std::shared_ptr<SpriteUI> sprite = std::make_shared<SpriteUI>();
    if (!sprite->Initialize(texture, error)) return false;

    if (!sprite->SetPivot({0.0f, 0.0f}) || !sprite->SetUV({0.0f, 0.0f}, {1.0f, artworkHeightRatio}))
    {
        error = "Scene background artwork area is invalid.";
        return false;
    }

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer)
    {
        error = "Renderer is unavailable.";
        return false;
    }
    const float width = static_cast<float>(renderer->GetWidth());
    const float height = static_cast<float>(renderer->GetHeight());
    m_BackgroundAspectRatio = static_cast<float>(texture->GetWidth()) / static_cast<float>(texture->GetHeight());
    m_BackgroundArtworkHeightRatio = artworkHeightRatio;
    if (!SetBackgroundLayout(*sprite, width, height))
    {
        error = "Scene background size is invalid.";
        return false;
    }
    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    if (!objects)
    {
        error = "ObjectManager is unavailable.";
        return false;
    }
    // 単色背景の場面は、画像の周囲と切り取った部分を黒で埋める。
    if (isOpaque)
    {
        const std::shared_ptr<SpriteUI> fill = std::make_shared<SpriteUI>();
        if (!fill->Initialize(texture, error)) return false;
        if (!fill->SetPivot({0.0f, 0.0f}) || !fill->SetColor({0.0f, 0.0f, 0.0f, 1.0f}) || !fill->SetSize({width, height}))
        {
            error = "Scene background fill is invalid.";
            return false;
        }
        objects->Add(fill);
        m_BackgroundFill = fill;
    }
    objects->Add(sprite);
    m_Background = sprite;
    return true;
}

bool SceneBase::SetBackgroundLayout(SpriteUI& sprite, float width, float height) const
{
    // 画像全体の縦横比で中央に配置し、切り取った上側を元の位置に描く。
    const float fittedWidth = std::min(width, height * m_BackgroundAspectRatio);
    const float fittedHeight = fittedWidth / m_BackgroundAspectRatio;
    if (!sprite.SetSize({fittedWidth, fittedHeight * m_BackgroundArtworkHeightRatio})) return false;
    sprite.GetTransform().SetPosition({(width - fittedWidth) * 0.5f, (height - fittedHeight) * 0.5f, 0.0f});
    return true;
}

void SceneBase::Update(Game& game, float deltaTime)
{
    (void)game;
    (void)deltaTime;
    if (const std::shared_ptr<SpriteUI> background = m_Background.lock())
    {
        if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
        {
            const float width = static_cast<float>(renderer->GetWidth());
            const float height = static_cast<float>(renderer->GetHeight());
            SetBackgroundLayout(*background, width, height);
            if (const std::shared_ptr<SpriteUI> fill = m_BackgroundFill.lock())
            {
                fill->SetSize({width, height});
            }
        }
    }
}
