#pragma once

#include <string>
#include <vector>
#include "Audio/SoundManager.h"

/// 同じ用途の素材は Files から一つ選ぶ。調整値は sounds.json が持つ。
struct SoundDefinition
{
    std::string Name;
    std::vector<std::string> Files;
    SoundSettings Settings;
};
