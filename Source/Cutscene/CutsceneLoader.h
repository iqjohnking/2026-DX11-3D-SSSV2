#pragma once

#include <string>
#include "Cutscene/CutsceneDefinition.h"

struct SceneDefinition;
struct SceneObjectDefinition;
enum class EnemyRobotAnimationState;

namespace CutsceneLoader
{
    // 参照先を検証し、再生用のコピーだけをワールド座標に変換する。
    bool Prepare(CutsceneDefinition& definition, const SceneDefinition& stage, bool isVictory, std::string& error);
    bool IsVictory(const SceneDefinition& stage, const CutsceneDefinition& definition);
    bool CanLand(const SceneObjectDefinition& object);
    bool SupportsAnimation(const SceneObjectDefinition& object, EnemyRobotAnimationState state);
    std::string Path(const SceneDefinition& stage, const std::string& id);
    bool Load(const SceneDefinition& stage, const std::string& id, CutsceneDefinition& outDefinition, std::string& error);
#if defined(_DEBUG)
    std::vector<std::string> ListPlayerActions(std::string& error);
    /// 読み込みと同じ規則で確かめてから書く。
    bool Save(const SceneDefinition& stage, const CutsceneDefinition& definition, std::string& error);
#endif
}
