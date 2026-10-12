#pragma once

#include <string>
class ShadowMapPass;
class Renderer;

namespace DebugUI_ShadowMapPass
{
    void Draw(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message);
}
