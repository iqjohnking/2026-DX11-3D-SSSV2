#pragma once

struct AreaCameraSettings;
struct AreaLightingSettings;


/// 配置データだけを編集する。実行中の Camera や Scene は変更しない。
namespace ImGui_AreaSettings
{
    bool DrawCamera(AreaCameraSettings& settings);
    bool DrawLighting(AreaLightingSettings& settings);
}
