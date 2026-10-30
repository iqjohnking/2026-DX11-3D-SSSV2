#pragma once

#include <string>
#include "UI/HUD/ActionHintsDefinition.h"

// assets/settings/action_hints.json を読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace ActionHintsDataLoader
{
    constexpr const char* kPath = "assets/settings/action_hints.json";

    bool Load(ActionHintsDefinition& outDefinition, std::string& error);
}
