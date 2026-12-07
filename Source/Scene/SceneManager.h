#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include "Scene/SceneName.h"

class Game;
class SceneBase;

/// 現在の SceneBase を所有し、ゲーム更新の境界で切り替える。
class SceneManager final
{
public:
    static std::shared_ptr<SceneManager> GetInstance();
    ~SceneManager();
    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;
    /// 新しい場面の所有権を受け取り、ゲーム更新の境界で切り替える。
    void ChangeScene(std::unique_ptr<SceneBase> scene);
    void ChangeScene(SceneName name);
    /// 予約済みか現在の場面から、旧タイトル → 新タイトル → GAME → RESULT → 旧タイトルの順に次を予約する。
    void ChangeToNextScene();
    /// 現場面を借用する。次の切り替え後に保持していた参照を使わない。
    SceneBase* GetCurrentScene() const { return m_CurrentScene.get(); }
    std::uint64_t GetSceneRevision() const { return m_SceneRevision; }
    bool IsLoading() const { return m_PreparingScene != nullptr || !m_LoadError.empty(); }
    const std::string& GetLoadError() const { return m_LoadError; }
    /// フレーム表示の完了を通知し、読み込み表示を出した後の準備を進められるようにする。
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
