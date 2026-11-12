#pragma once

#include <memory>
#include <string>
#include "Audio/AudioSource.h"
#include "Scene/Stage/Flow/VictorySettings.h"

class PlayableCharacterBase;
class SceneDefinitionApplier;

// ステージの成立条件と演出の進行を持つ。UI と Scene の切り替えは扱わない。
class StageFlowController final
{
public:
    bool Initialize(std::weak_ptr<PlayableCharacterBase> player, std::string& error);
    // 条件成立を検出したフレームは true。開始に失敗した場合は次フレームに再試行する。
    bool ProcessConditions(const SceneDefinitionApplier& objects);
    // 結果画面への遷移要求を返す。切り替えは呼び出し側が予約する。
    bool UpdatePresentation(float realDeltaTime);
    bool IsGameplayActive() const { return m_Progress == Progress::Playing; }
    bool IsVictoryActive() const { return !IsGameplayActive(); }
    bool IsWaitingForConfirm() const { return m_Progress == Progress::WaitingForConfirm; }

private:
    enum class Progress { Playing, Victory, WaitingForConfirm };
    Progress m_Progress = Progress::Playing;
    VictorySettings m_VictorySettings;
    AudioSource m_VictorySound;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    void BeginVictory();
};
