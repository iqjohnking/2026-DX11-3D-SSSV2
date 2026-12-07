#pragma once

#include <string>
class ShadowMapPass;
class Renderer;
/// 陰影設定を編集し、ShadowMapPass へ即時反映する。
namespace ImGui_ShadowSettings
{
    bool Draw(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message);
}
