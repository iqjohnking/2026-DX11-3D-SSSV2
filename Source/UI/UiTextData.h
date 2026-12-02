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
    PromptBackOrPause,
    PromptSelect,
    PromptSelectDirections,
    PromptAdjust,
    PromptChangeTab,
    PromptResetItem,
    PromptResetTab,
    PromptConfirm,
    PromptReturnToTitle,
    PromptLoadErrorReturnToTitle,
    PromptHoldForResult,
    PromptRetry,
    PromptHoldToSkip,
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
    HudJustEvade,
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
    // 表示中の言語の項目を「ファイル.texts.キー.言語」の形で返す。文中の誤りの報告に使う。
    std::string GetEntryPath(UiTextId id);
}
