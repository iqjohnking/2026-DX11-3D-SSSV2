#pragma once

#include <string>
#include <nlohmann/json.hpp>

#include "Object/Character/Lucian/Action/LucianActionSettings.h"

/// lucian.json の Action 部分（actionDefaults・phaseDefaults・actions・freeTransitions・cameraShots・expressions）と型の変換。
/// ファイルの読み書き、形式の版、音や粒子の存在確認は LucianDataLoader が行う。
namespace LucianActionSettingsLoader
{
    std::vector<LucianTransitionRule> ReadFreeTransitions(const nlohmann::json& document, const std::string& context);
    /// legacyCounter は旧形式（版 10）の根にあった justEvadeAttack。新形式では null。
    LucianActionSettingsSet Read(const nlohmann::json& document, const nlohmann::json& legacyCounter, bool isAirCounterRequired,
        const std::string& context);
#if defined(_DEBUG)
    /// 動作の設定、通常時の接続規則、運鏡、表情を JSON に書く。動作と各段階の共通値は defaults を使う。
    void Write(nlohmann::ordered_json& document, const LucianActionSettingsSet& actionSettingsSet);
#endif
}
