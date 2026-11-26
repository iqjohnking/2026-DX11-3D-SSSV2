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
    PromptStart,
    PromptMove,
    PromptHeight,
    PromptLook,
    PromptToggleHud,
    PromptBack,
    PromptSelect,
    PromptAdjust,
    PromptChangeTab,
    PromptResetItem,
    PromptResetTab,
    PromptConfirm,
    PromptReturnToTitle,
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
    PauseWindowMode,
    PauseResolution,
    PauseWindowed,
    PauseBorderless,
    Pause720p,
    Pause900p,
    Pause1080p,
    Pause1440p,
    Pause2160p,
    PauseFrameLimit,
    PauseFps30,
    PauseFps60,
    PauseFpsUnlimited,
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
