#pragma once

#include <array>
#include <string>

enum class UiTextId
{
    PausePhoto,
    PauseOptions,
    PauseResume,
    PauseReturnToTitle,
    PauseCamera,
    PauseAudio,
    PauseDisplay,
    PauseOff,
    PauseOn,
    PauseLow,
    PauseStandard,
    PauseHigh,
    PauseCloth,
    PauseBone,
    PausePhotoHint,
    PauseOptionsHint,
    PauseMainHint,
    PauseResetPage,
    PauseConfirmTitle,
    PauseResetItem,
    PauseYes,
    PauseNo,
    PauseCameraViewMovement,
    PauseInvertLookY,
    PauseInvertLookX,
    PauseInvertMouseY,
    PauseInvertMouseX,
    PauseMouseSensitivity,
    PauseLookSensitivity,
    PauseMasterVolume,
    PauseBgmVolume,
    PauseSeVolume,
    PauseShadowQuality,
    PauseSkirtMotion,
    HudHealthLabel,
    Count
};

struct UiTextData
{
    std::array<std::wstring, static_cast<std::size_t>(UiTextId::Count)> Texts;

    const std::wstring& GetText(UiTextId id) const { return Texts[static_cast<std::size_t>(id)]; }
};

namespace UiTextLoader
{
    bool Load(UiTextData& outData, std::string& error);
}
