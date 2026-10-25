#pragma once

#include <string>
#include <vector>
#include "SoundDefinition.h"

namespace SoundDefinitionsLoader
{
    bool Load(std::vector<SoundDefinition>& outDefinitions, std::string& error);
}
