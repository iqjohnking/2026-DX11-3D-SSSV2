#pragma once

#include <string>
#include <vector>
#include "Audio/SoundDefinition.h"

namespace SoundDefinitionsLoader
{
    bool Load(std::vector<SoundDefinition>& outDefinitions, std::string& error);
}
