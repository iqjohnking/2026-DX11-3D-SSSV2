#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include "Scene/SceneFlow/SceneFlowData.h"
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
    /// 予約済みか現在の場面から、TITLE → GAME → RESULT → TITLE の順に次を予約する。
    void ChangeToNextScene();
    /// 現場面を借用する。次の切り替え後に保持していた参照を使わない。
    SceneBase* GetCurrentScene() const { return m_CurrentScene.get(); }
    std::uint64_t GetSceneRevision() const { return m_SceneRevision; }
    bool IsLoading() const { return m_PreparingScene != nullptr || !m_LoadError.empty(); }
    const std::string& GetLoadError() const { return m_LoadError; }
    /// 切り替えを予約し、前の場面が暗くなるのを待っている間。
    bool IsChangePending() const { return m_PendingScene != nullptr; }
    /// 画面全体に重ねる黒の濃さ。0 は透明、1 は真っ黒。
    float GetFadeAlpha() const;
    void SetTransitionSettings(const SceneTransitionSettings& settings) { m_Transition = settings; }
    const SceneTransitionSettings& GetTransitionSettings() const { return m_Transition; }
    /// フレーム表示の完了を通知し、読み込み表示を出した後の準備を進められるようにする。
    void NotifyFramePresented();

private:
    friend class Game;
    SceneManager();
    bool ApplyPendingScene(Game& game, std::string& error);
    void Shutdown();
    bool InitializePreparedScene(Game& game, std::string& error);
    bool FailTransition(Game& game, std::string& error);
    /// 切り替えを待つ間と読み込みが済んだ後は暗くし、それ以外は明ける。ApplyPendingScene の前に呼ぶ。
    void UpdateFade(float realDeltaTime);
    std::unique_ptr<SceneBase> m_CurrentScene;
    std::unique_ptr<SceneBase> m_PendingScene;
    std::unique_ptr<SceneBase> m_PreparingScene;
    std::string m_LoadError;
    bool m_IsLoadingFramePresented = false;
    bool m_IsPreloadStarted = false;
    SceneTransitionSettings m_Transition;
    // 暗転の進み具合。起動直後は真っ黒から最初の場面を明ける。
    float m_FadeProgress = 1.0f;
    std::uint64_t m_SceneRevision = 0;
};
