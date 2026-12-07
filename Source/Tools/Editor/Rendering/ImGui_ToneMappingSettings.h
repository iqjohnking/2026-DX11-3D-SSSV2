#pragma once

class ToneMappingPass;
/// Tone Mapping の設定を編集し、ToneMappingPass へ即時反映する。
namespace ImGui_ToneMappingSettings
{
    bool Draw(ToneMappingPass& toneMappingPass);
}
