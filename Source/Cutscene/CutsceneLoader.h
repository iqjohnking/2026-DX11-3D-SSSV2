#pragma once

#include <string>
#include <vector>
#include "Cutscene/CutsceneDefinition.h"

struct SceneDefinition;
struct SceneObjectDefinition;
enum class EnemyRobotAnimationState;

namespace CutsceneLoader
{
    // 配置の中の参照先を確かめ、再生用のコピーだけをワールド座標に変換する。ファイルは読まない。
    // 演出そのものの内容は Load が検証済み。編集中の下書きは、先に ValidateDraft を通す。
    bool Prepare(CutsceneDefinition& definition, const SceneDefinition& stage, bool isVictory, std::string& error);
    bool IsVictory(const SceneDefinition& stage, const CutsceneDefinition& definition);
    bool CanLand(const SceneObjectDefinition& object);
    bool SupportsAnimation(const SceneObjectDefinition& object, EnemyRobotAnimationState state);
    std::string Path(const SceneDefinition& stage, const std::string& id);
    bool Load(const SceneDefinition& stage, const std::string& id, CutsceneDefinition& outDefinition, std::string& error);
#if defined(_DEBUG)
    /// 演出の内容を確かめるときに読む設定ファイル。どれかが変わったら、検証し直す必要がある。
    std::vector<std::string> ListCheckedSettings();
    /// 編集中の下書きを、読み込みと同じ規則で確かめる。
    bool ValidateDraft(CutsceneDefinition& definition, const SceneDefinition& stage, std::string& error);
    std::vector<std::string> ListPlayerActions(std::string& error);
    /// 読み込みと同じ規則で確かめてから書く。
    bool Save(const SceneDefinition& stage, const CutsceneDefinition& definition, std::string& error);
#endif
}
