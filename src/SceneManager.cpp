#include "SceneManager.h"

#include <stdexcept>

#include "TitleScene.h"
#include "GameScene.h"
#include "ResultScene.h"

std::shared_ptr<SceneManager> SceneManager::GetInstance()
{
    static std::shared_ptr<SceneManager> instance(new SceneManager());
    return instance;
}
void SceneManager::ChangeScene(std::unique_ptr<SceneBase> scene)
{
    if (!scene)
        throw std::invalid_argument("SceneManager::ChangeScene requires a scene");
    // コールバック中の SceneBase を破棄せず、次のフレームまで切り替えを保留する。
    m_PendingScene = std::move(scene);
}
void SceneManager::ChangeScene(SceneName name)
{
    switch (name)
    {
    case SceneName::TITLE:
        ChangeScene(std::make_unique<TitleScene>());
        return;
    case SceneName::GAME:
        ChangeScene(std::make_unique<GameScene>());
        return;
    case SceneName::RESULT:
        ChangeScene(std::make_unique<ResultScene>());
        return;
    }
    throw std::invalid_argument("Unknown SceneName");
}
void SceneManager::ChangeToNextScene()
{
    // 適用前に再度要求された場合も、予約済みの場面から一つ進める。
    const SceneBase* scene = m_PendingScene ? m_PendingScene.get() : m_CurrentScene.get();
    if (!scene)
    {
        ChangeScene(SceneName::TITLE);
        return;
    }
    switch (scene->GetName())
    {
    case SceneName::TITLE: ChangeScene(SceneName::GAME); return;
    case SceneName::GAME: ChangeScene(SceneName::RESULT); return;
    case SceneName::RESULT: ChangeScene(SceneName::TITLE); return;
    }
}
bool SceneManager::ApplyPendingScene(std::string& error)
{
    error.clear();
    if (!m_PendingScene)
        return true;
    // 新しい場面の初期化が失敗した場合、現在の場面を維持する。
    if (!m_PendingScene->Initialize(error))
    {
        m_PendingScene.reset();
        return false;
    }
    m_CurrentScene = std::move(m_PendingScene);
    ++m_SceneRevision;
    return true;
}
void SceneManager::Shutdown()
{
    m_PendingScene.reset();
    m_CurrentScene.reset();
}
