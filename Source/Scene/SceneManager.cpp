#include "Scene/SceneManager.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "Core/Game.h"

#include "Object/ObjectManager.h"

#include "Resource/ResourceManager.h"

#include "Scene/SceneBase.h"
#include "Scene/Scenes/GameScene.h"
#include "Scene/Scenes/ResultScene.h"
#include "Scene/Scenes/StartMenuTitleScene.h"
#include "Scene/Scenes/ShowcaseTitleScene.h"
#include "Scene/Scenes/DesertTitleScene.h"

SceneManager::SceneManager() = default;
SceneManager::~SceneManager() = default;

std::shared_ptr<SceneManager> SceneManager::GetInstance()
{
    static std::shared_ptr<SceneManager> instance(new SceneManager());
    return instance;
}
void SceneManager::ChangeScene(std::unique_ptr<SceneBase> scene)
{
    if (!scene)
    {
        throw std::invalid_argument("SceneManager::ChangeScene requires a scene");
    }
    // コールバック中の SceneBase を破棄せず、次のフレームまで切り替えを保留する。
    m_PendingScene = std::move(scene);
}
void SceneManager::ChangeScene(SceneName name)
{
    switch (name)
    {
    case SceneName::Title:
        ChangeScene(std::make_unique<DesertTitleScene>());
        return;
    case SceneName::StartMenuTitle:
        ChangeScene(std::make_unique<StartMenuTitleScene>());
        return;
    case SceneName::ShowcaseTitle:
        ChangeScene(std::make_unique<ShowcaseTitleScene>());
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
        ChangeScene(SceneName::Title);
        return;
    }
    switch (scene->GetName())
    {
    // 旧タイトルは流れから外したので、どちらからも本編へ進む。
    case SceneName::Title:
    case SceneName::StartMenuTitle:
    case SceneName::ShowcaseTitle: ChangeScene(SceneName::GAME); return;
    case SceneName::GAME: ChangeScene(SceneName::RESULT); return;
    case SceneName::RESULT: ChangeScene(SceneName::Title); return;
    }
}
float SceneManager::GetFadeAlpha() const
{
    // 頭と尾をゆっくりにする。
    return m_FadeProgress * m_FadeProgress * (3.0f - 2.0f * m_FadeProgress);
}

void SceneManager::UpdateFade(float realDeltaTime)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    const bool isReadyToInitialize = m_PreparingScene && m_IsPreloadStarted && resources && resources->IsPreloadReady();
    if (m_PendingScene || isReadyToInitialize)
    {
        m_FadeProgress = (m_Transition.FadeOutSeconds > 0.0f) ? std::min(1.0f, m_FadeProgress + realDeltaTime / m_Transition.FadeOutSeconds) : 1.0f;
        return;
    }
    m_FadeProgress = (m_Transition.FadeInSeconds > 0.0f) ? std::max(0.0f, m_FadeProgress - realDeltaTime / m_Transition.FadeInSeconds) : 0.0f;
}

bool SceneManager::ApplyPendingScene(Game& game, std::string& error)
{
    error.clear();
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    // 前の場面が暗くなり切ってから切り替える。
    if (m_PendingScene && m_FadeProgress >= 1.0f)
    {
        // 背景処理が参照する Scene を破棄する前に、必ず処理を回収する。
        resources->CancelPreload();
        m_PreparingScene.reset();
        // 前の場面は破棄時に演出を止め、敵とカメラを元へ戻す。作り直した世界へ触れないよう、世界より先に破棄する。
        m_CurrentScene.reset();
        game.ClearWorld();
        ++m_SceneRevision;
        m_LoadError.clear();
        m_IsLoadingFramePresented = false;
        m_IsPreloadStarted = false;
        m_PreparingScene = std::move(m_PendingScene);
        if (!m_PreparingScene->IsPreloadRequired())
        {
            return InitializePreparedScene(game, error);
        }
    }
    if (!m_PreparingScene || !m_IsLoadingFramePresented) return true;

    if (!m_IsPreloadStarted)
    {
        SceneBase* target = m_PreparingScene.get();
        if (!target)
        {
            error = "The target scene is unavailable.";
            return FailTransition(game, error);
        }
        if (!resources->BeginPreload([target](const std::atomic_bool& cancelled, std::string& loadError)
            { return target->PreloadResources(cancelled, loadError); }, error))
        {
            return FailTransition(game, error);
        }
        m_IsPreloadStarted = true;
        return true;
    }
    // 読み込み画面も暗くし切ってから、次の場面を作る。
    if (!resources->IsPreloadReady() || m_FadeProgress < 1.0f) return true;

    if (!resources->FinishPreload(error))
    {
        return FailTransition(game, error);
    }
    m_IsPreloadStarted = false;
    if (!InitializePreparedScene(game, error)) return false;

    // 前の場面だけが使っていた画像は、次の場面が必要な分を持ってから手放す。
    resources->ReleaseUnusedTextures();
    return true;
}

// TITLE・GAME・RESULT は必ずここから一度だけ Initialize する。
bool SceneManager::InitializePreparedScene(Game& game, std::string& error)
{
    if (!m_PreparingScene)
    {
        error = "The target scene is unavailable.";
        return FailTransition(game, error);
    }
    try
    {
        if (!m_PreparingScene->Initialize(game, error))
        {
            return FailTransition(game, error);
        }
        game.GetObjectManager().ApplyPendingObjects();
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return FailTransition(game, error);
    }
    m_CurrentScene = std::move(m_PreparingScene);
    m_LoadError.clear();
    return true;
}

bool SceneManager::FailTransition(Game& game, std::string& error)
{
    // 切り替えと同じ順。初期化の途中で始めた演出が、作り直した世界へ触れないようにする。
    m_PreparingScene.reset();
    game.ClearWorld();
    m_IsPreloadStarted = false;
    if (error.empty())
    {
        error = "Scene initialization failed.";
    }
    m_LoadError = error;
    return false;
}

void SceneManager::NotifyFramePresented()
{
    if (m_PreparingScene)
    {
        m_IsLoadingFramePresented = true;
    }
}

void SceneManager::Shutdown()
{
    if (const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance())
    {
        resources->CancelPreload();
    }
    m_PendingScene.reset();
    m_PreparingScene.reset();
    m_CurrentScene.reset();
    m_LoadError.clear();
    m_IsPreloadStarted = false;
    m_IsLoadingFramePresented = false;
}
