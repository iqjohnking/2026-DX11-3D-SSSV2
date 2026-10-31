#include "Scene/SceneBase.h"

#include "Core/Game.h"

#include "Graphics/Device/Renderer.h"

#include "Object/ObjectManager.h"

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
bool SceneBase::InitializeBackground(const std::string& texturePath, std::string& error)
{
    std::shared_ptr<SpriteUI> sprite = std::make_shared<SpriteUI>();
    if (!sprite || !sprite->Initialize(texturePath, error)) return false;

    if (!sprite->SetPivot({0.0f, 0.0f})) return false;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer)
    {
        error = "Renderer is unavailable.";
        return false;
    }
    if (!sprite->SetSize({static_cast<float>(renderer->GetWidth()), static_cast<float>(renderer->GetHeight())}))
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
    objects->Add(sprite);
    m_Background = sprite;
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
            background->SetSize({static_cast<float>(renderer->GetWidth()), static_cast<float>(renderer->GetHeight())});
        }
    }
}
