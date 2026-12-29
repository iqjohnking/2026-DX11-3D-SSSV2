#pragma once

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "Scene/Definition/SceneDefinition.h"

class CutsceneSystem;
class EnemyBase;
class SceneDefinitionApplier;
class StageDoor;
class StageProgress;

/// 関卡の機関（扉・敵の召喚）を動かす唯一の窓口。条件を満たした規則と、演出の出来事の両方がここを通す。
class StageMechanismController final
{
public:
    /// ゴールに触れて勝った時の演出。
    static constexpr const char* kGoalVictoryCutscene = "victory";

    StageMechanismController() = default;
    StageMechanismController(const StageMechanismController&) = delete;
    StageMechanismController& operator=(const StageMechanismController&) = delete;

    void Initialize(const SceneDefinition& definition, const SceneDefinitionApplier& objects);
    /// 再生中の演出がない時に呼ぶ。同じルールの達成状態と待機中の演出 ID を引き継ぐ。
    void Rebuild(const SceneDefinition& definition);
    /// 撃破進捗とゴールへの接触を検査する。成立済みのルールは繰り返さない。
    void UpdateRules(const StageProgress& progress);
    /// 待機中の演出を、一つ始まるまで順に試す。失敗した要求は繰り返さない。
    void PlayPendingCutscene(CutsceneSystem& cutscenes);
#if defined(_DEBUG)
    bool HasPendingCutscene() const { return !m_PendingCutscenes.empty() || !m_RequestedVictory.empty(); }
    /// 演出の改名を規則と待機中の要求に反映する。成立済みの規則は、名前が変わっても繰り返さない。
    void RenameCutscene(const std::string& id, const std::string& newId);
#endif

    /// id が有効な扉を指していれば true。演出は始める前にこれで確かめる。
    bool CanMoveDoor(const std::string& id) const { return FindDoor(id) != nullptr; }
    /// 扉を開き始める。見つからなければ false。
    bool OpenDoor(const std::string& id);
    /// 扉を閉じ始める。見つからなければ false。
    bool CloseDoor(const std::string& id);
    /// 動いている途中の扉を、動き終えた状態にする。
    void FinishDoor(const std::string& id);
    /// 動いている途中の扉を進める。止めたい場面（ポーズなど）では呼ばない。
    void UpdateDoors(float deltaTime);

    /// どの id も、場面に残っている敵を指していれば true。演出は始める前にこれで確かめる。
    bool CanSummonEnemies(const std::vector<std::string>& ids) const;
    /// 隠れている敵を現す。現れた後の動き（落下・浮上）は敵自身が行う。すでに出ている敵と倒された敵は飛ばす。
    void SummonEnemies(const std::vector<std::string>& ids);
    /// 勝利の規則が成立するかゴールに触れた時の、勝利演出の ID。まだなら空。勝敗は場面が決める。
    const std::string& GetRequestedVictory() const { return m_RequestedVictory; }

private:
    std::shared_ptr<StageDoor> FindDoor(const std::string& id) const;
    std::shared_ptr<EnemyBase> FindEnemy(const std::string& id) const;
    bool IsSatisfied(const StageMechanismDefinition& rule, const StageProgress& progress) const;
    bool IsGoalTouched() const;
    // 最初に決まった勝ち方の演出を使う。
    void RequestVictory(const std::string& request);

    struct RuleState
    {
        StageMechanismDefinition Definition;
        bool HasTriggered = false;
    };
    const SceneDefinitionApplier* m_Objects = nullptr;
    std::vector<RuleState> m_Rules;
    std::deque<std::string> m_PendingCutscenes;
    std::string m_RequestedVictory;
};
