#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include "Scene/SceneName.h"

class Game;
class SceneBase;

// 現在の SceneBase を所有し、ゲーム更新の境界で切り替える。
class SceneManager final
{
public:
    static std::shared_ptr<SceneManager> GetInstance();
    ~SceneManager();
    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;
    void ChangeScene(std::unique_ptr<SceneBase> scene);
    void ChangeScene(SceneName name);
    // 旧タイトル → 新タイトル → GAME → RESULT の順で切り替えを予約する。
    void ChangeToNextScene();
    SceneBase* GetCurrentScene() const { return m_CurrentScene.get(); }
    std::uint64_t GetSceneRevision() const { return m_SceneRevision; }
    bool IsLoading() const { return m_PreparingScene != nullptr || !m_LoadError.empty(); }
    const std::string& GetLoadError() const { return m_LoadError; }
    void NotifyFramePresented();

private:
    friend class Game;
    SceneManager();
    bool ApplyPendingScene(Game& game, std::string& error);
    void Shutdown();
    bool InitializePreparedScene(Game& game, std::string& error);
    bool FailTransition(Game& game, std::string& error);
    std::unique_ptr<SceneBase> m_CurrentScene;
    std::unique_ptr<SceneBase> m_PendingScene;
    std::unique_ptr<SceneBase> m_PreparingScene;
    std::string m_LoadError;
    bool m_IsLoadingFramePresented = false;
    bool m_IsPreloadStarted = false;
    std::uint64_t m_SceneRevision = 0;
};
