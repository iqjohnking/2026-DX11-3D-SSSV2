#pragma once

#include <string>
#include <nlohmann/json.hpp>

#include "Object/Character/Lucian/Action/LucianActionSettings.h"

// lucian.json の Action 部分（actionDefaults・phaseDefaults・actions・freeTransitions・cameraShots）と型の変換。
// ファイルの読み書き、形式の版、音や粒子の存在確認は LucianDataLoader が行う。
namespace LucianActionSettingsLoader
{
    // legacyCounter は旧形式（版 10）の根にあった justEvadeAttack。新形式では null。
    LucianActionSettingsSet Read(const nlohmann::json& document, const nlohmann::json& legacyCounter, const std::string& context);
#if defined(_DEBUG)
    // Action 部分を書き換える。各項目は defaults との差分だけを書く。
    void Write(nlohmann::ordered_json& document, const LucianActionSettingsSet& actionSettingsSet);
#endif
}
