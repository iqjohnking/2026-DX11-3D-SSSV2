#pragma once

#include <string>

struct aiScene;

namespace AssimpSceneReport
{
    bool Write(
        const aiScene* scene,
        const std::string& modelPath,
        unsigned int postProcessFlags);
}
