/// @file
/// @brief 表示文の CSV を読み、画面が使う識別子へ対応付ける。

#include "UI/UiTextData.h"

#include <algorithm>
#include <array>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <rapidcsv/rapidcsv.h>

#include "Core/EnumTable.h"
#include "File/AssetPath.h"

#include "Graphics/Text/TextRenderer.h"

namespace
{
    constexpr const char* kPath = "assets/settings/ui_text.csv";
    constexpr const char* kLanguages[] = {"en", "ja", "zh-TW"};
    constexpr const char* kActiveLanguage = "ja";

    struct TextKey
    {
        UiTextId Id;
        std::string_view Key;
    };

    // 並び順に意味はない。UiTextId と CSV の id を一行ずつ結び付ける。
    constexpr TextKey kTextKeys[] =
    {
        {UiTextId::PausePhoto, "pause.photo"},
        {UiTextId::PauseOptions, "pause.options"},
        {UiTextId::PauseResume, "pause.main.resume"},
        {UiTextId::PauseReturnToTitle, "pause.main.returnToTitle"},
        {UiTextId::PauseCamera, "pause.page.camera"},
        {UiTextId::PauseAudio, "pause.page.audio"},
        {UiTextId::PauseDisplay, "pause.page.display"},
        {UiTextId::PauseOff, "pause.choice.off"},
        {UiTextId::PauseOn, "pause.choice.on"},
        {UiTextId::PauseLow, "pause.choice.shadow.low"},
        {UiTextId::PauseStandard, "pause.choice.shadow.standard"},
        {UiTextId::PauseHigh, "pause.choice.shadow.high"},
        {UiTextId::PauseCloth, "pause.choice.skirt.cloth"},
        {UiTextId::PauseBone, "pause.choice.skirt.bone"},
        {UiTextId::PromptStart, "prompt.start"},
        {UiTextId::PromptMove, "prompt.move"},
        {UiTextId::PromptHeight, "prompt.height"},
        {UiTextId::PromptLook, "prompt.look"},
        {UiTextId::PromptToggleHud, "prompt.toggleHud"},
        {UiTextId::PromptBack, "prompt.back"},
        {UiTextId::PromptBackOrPause, "prompt.backOrPause"},
        {UiTextId::PromptSelect, "prompt.select"},
        {UiTextId::PromptSelectDirections, "prompt.selectDirections"},
        {UiTextId::PromptAdjust, "prompt.adjust"},
        {UiTextId::PromptChangeTab, "prompt.changeTab"},
        {UiTextId::PromptResetItem, "prompt.resetItem"},
        {UiTextId::PromptResetTab, "prompt.resetTab"},
        {UiTextId::PromptConfirm, "prompt.confirm"},
        {UiTextId::PromptReturnToTitle, "prompt.returnToTitle"},
        {UiTextId::PromptLoadErrorReturnToTitle, "prompt.loadErrorReturnToTitle"},
        {UiTextId::PromptViewResult, "prompt.viewResult"},
        {UiTextId::PromptRetry, "prompt.retry"},
        {UiTextId::PromptHoldToSkip, "prompt.holdToSkip"},
        {UiTextId::PauseResetPage, "pause.confirm.resetPage"},
        {UiTextId::PauseConfirmTitle, "pause.confirm.returnToTitle"},
        {UiTextId::PauseResetItem, "pause.confirm.resetItem"},
        {UiTextId::PauseYes, "pause.confirm.yes"},
        {UiTextId::PauseNo, "pause.confirm.no"},
        {UiTextId::PauseCameraViewMovement, "pause.setting.cameraViewMovement"},
        {UiTextId::PauseAutoTurnSpeed, "pause.setting.autoTurnSpeed"},
        {UiTextId::PauseInvertLookY, "pause.setting.invertLookY"},
        {UiTextId::PauseInvertLookX, "pause.setting.invertLookX"},
        {UiTextId::PauseInvertMouseY, "pause.setting.invertMouseY"},
        {UiTextId::PauseInvertMouseX, "pause.setting.invertMouseX"},
        {UiTextId::PauseMouseSensitivity, "pause.setting.mouseSensitivity"},
        {UiTextId::PauseLookSensitivity, "pause.setting.lookSensitivity"},
        {UiTextId::PauseMasterVolume, "pause.setting.masterVolume"},
        {UiTextId::PauseBgmVolume, "pause.setting.bgmVolume"},
        {UiTextId::PauseSeVolume, "pause.setting.seVolume"},
        {UiTextId::PauseWindowMode, "pause.setting.windowMode"},
        {UiTextId::PauseResolution, "pause.setting.resolution"},
        {UiTextId::PauseWindowed, "pause.choice.windowed"},
        {UiTextId::PauseBorderless, "pause.choice.borderless"},
        {UiTextId::Pause720p, "pause.choice.720p"},
        {UiTextId::Pause900p, "pause.choice.900p"},
        {UiTextId::Pause1080p, "pause.choice.1080p"},
        {UiTextId::Pause1440p, "pause.choice.1440p"},
        {UiTextId::Pause2160p, "pause.choice.2160p"},
        {UiTextId::PauseFrameLimit, "pause.setting.frameLimit"},
        {UiTextId::PauseFps30, "pause.choice.fps30"},
        {UiTextId::PauseFps60, "pause.choice.fps60"},
        {UiTextId::PauseFpsUnlimited, "pause.choice.fpsUnlimited"},
        {UiTextId::PauseShadowQuality, "pause.setting.shadowQuality"},
        {UiTextId::PauseSkirtMotion, "pause.setting.skirtMotion"},
        {UiTextId::HudHealthLabel, "hud.health.label"},
        {UiTextId::HudJustEvade, "hud.justEvade"},
        {UiTextId::HudJustEvadeCounterReady, "hud.justEvadeCounterReady"},
        {UiTextId::PauseControls, "pause.page.controls"},
        {UiTextId::PauseControlsKeyboard, "pause.controls.keyboard"},
        {UiTextId::PauseControlsMouse, "pause.controls.mouse"},
        {UiTextId::PauseControlsGamepad, "pause.controls.gamepad"},
        {UiTextId::PauseControlsGroupCombat, "pause.controls.group.combat"},
        {UiTextId::PauseControlsGroupGeneral, "pause.controls.group.general"},
        {UiTextId::PauseControlsGroupDrone, "pause.controls.group.drone"},
        {UiTextId::PauseControlsGroupCombo, "pause.controls.group.combo"},
        {UiTextId::PauseControlsGroupFixed, "pause.controls.group.fixed"},
        {UiTextId::PauseControlsLightAttack, "pause.controls.lightAttack"},
        {UiTextId::PauseControlsHeavyAttack, "pause.controls.heavyAttack"},
        {UiTextId::PauseControlsDash, "pause.controls.dash"},
        {UiTextId::PauseControlsJump, "pause.controls.jump"},
        {UiTextId::PauseControlsLockOn, "pause.controls.lockOn"},
        {UiTextId::PauseControlsGuard, "pause.controls.guard"},
        {UiTextId::PauseControlsSelfDestruct, "pause.controls.selfDestruct"},
        {UiTextId::PauseControlsInteract, "pause.controls.interact"},
        {UiTextId::PauseControlsCameraReset, "pause.controls.cameraReset"},
        {UiTextId::PauseControlsWalk, "pause.controls.walk"},
        {UiTextId::PauseControlsDroneFire, "pause.controls.droneFire"},
        {UiTextId::PauseControlsComboModifier, "pause.controls.comboModifier"},
        {UiTextId::PauseControlsDroneProgram, "pause.controls.droneProgram"},
        {UiTextId::PauseControlsMove, "pause.controls.move"},
        {UiTextId::PauseControlsLook, "pause.controls.look"},
        {UiTextId::PauseControlsWaiting, "pause.controls.waiting"},
        {UiTextId::PauseControlsSwapped, "pause.controls.swapped"},
        {UiTextId::PauseControlsReserved, "pause.controls.reserved"},
        {UiTextId::PromptChangeBinding, "prompt.changeBinding"},
        {UiTextId::PromptCancel, "prompt.cancel"},
        {UiTextId::HudVictory, "hud.victory"},
        {UiTextId::HudGameOver, "hud.gameOver"},
        {UiTextId::HudHintAttackA, "hud.hint.attackA"},
        {UiTextId::HudHintAttackB, "hud.hint.attackB"},
        {UiTextId::HudHintAttackC, "hud.hint.attackC"},
        {UiTextId::HudHintHeavyAttack, "hud.hint.heavyAttack"},
        {UiTextId::HudHintAirHeavyAttack, "hud.hint.airHeavyAttack"},
        {UiTextId::HudHintAirAttack, "hud.hint.airAttack"},
        {UiTextId::HudHintJump, "hud.hint.jump"},
        {UiTextId::HudHintDoubleJump, "hud.hint.doubleJump"},
        {UiTextId::HudHintDodge, "hud.hint.dodge"},
        {UiTextId::HudHintContinueRun, "hud.hint.continueRun"},
        {UiTextId::HudHintJustEvadeCounter, "hud.hint.justEvadeCounter"},
        {UiTextId::HudHintJustEvadeWarp, "hud.hint.justEvadeWarp"},
        {UiTextId::HudHintHoldSuffix, "hud.hint.holdSuffix"},
        {UiTextId::LoadingError, "loading.error"},
        {UiTextId::PauseMessagePhotoFailed, "pause.message.photoFailed"},
        {UiTextId::PauseMessageSettingsKept, "pause.message.settingsKept"},
        {UiTextId::PauseMessageSettingsLoadFailed, "pause.message.settingsLoadFailed"},
        {UiTextId::PauseMessageSettingsReset, "pause.message.settingsReset"},
        {UiTextId::PauseMessageDisplayFailed, "pause.message.displayFailed"},
        {UiTextId::PauseMessageDisplayRestoreFailed, "pause.message.displayRestoreFailed"},
        {UiTextId::AppConfirmQuit, "app.confirmQuit"},
    };

    static_assert(std::size(kTextKeys) == static_cast<std::size_t>(UiTextId::Count), "kTextKeys must list every UiTextId.");
    static_assert(EnumTable::HasUniqueValues(kTextKeys, &TextKey::Id), "kTextKeys must not repeat a UiTextId.");
    static_assert(EnumTable::HasUniqueValues(kTextKeys, &TextKey::Key), "kTextKeys must not repeat a CSV id.");
}

// ===== 準備 =====

bool UiTextLoader::Load(UiTextData& outData, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error(std::string(kPath) + ": cannot open the file.");
        }
        // 見出しも通常の行として読み、列の並びを自分で確かめる。引用符で囲んだ改行は文の一部として残す。
        const rapidcsv::Document document(file, rapidcsv::LabelParams(-1, -1), rapidcsv::SeparatorParams(',', false, true, true));
        std::vector<std::string> header{"id"};
        header.insert(header.end(), std::begin(kLanguages), std::end(kLanguages));
        if (document.GetRowCount() == 0 || document.GetRow<std::string>(0) != header)
        {
            throw std::runtime_error(std::string(kPath) + ": the first row must be id,en,ja,zh-TW.");
        }

        UiTextData data;
        std::array<bool, static_cast<std::size_t>(UiTextId::Count)> isFound{};
        for (std::size_t row = 1; row < document.GetRowCount(); ++row)
        {
            const std::vector<std::string> cells = document.GetRow<std::string>(row);
            // 表計算ソフトが残す空の行は読み飛ばす。
            if (std::ranges::all_of(cells, [](const std::string& cell) { return cell.empty(); })) continue;

            const std::string rowPath = std::string(kPath) + " row " + std::to_string(row + 1);
            if (cells.size() != header.size())
            {
                throw std::runtime_error(rowPath + " (" + cells.front() + "): expected 4 columns. Quote text that contains a comma.");
            }
            const std::string& id = cells.front();
            const auto found = std::ranges::find(kTextKeys, std::string_view(id), &TextKey::Key);
            if (found == std::end(kTextKeys))
            {
                throw std::runtime_error(rowPath + ": unknown id \"" + id + "\".");
            }
            const std::size_t index = static_cast<std::size_t>(found->Id);
            if (isFound[index])
            {
                throw std::runtime_error(rowPath + ": duplicate id \"" + id + "\".");
            }
            isFound[index] = true;
            for (std::size_t language = 0; language < std::size(kLanguages); ++language)
            {
                const std::string& value = cells[language + 1];
                const std::string entryPath = std::string(kPath) + "." + id + "." + kLanguages[language];
                if (value.find_first_not_of(" \t\r\n") == std::string::npos)
                {
                    throw std::runtime_error(entryPath + ": expected non-empty text.");
                }
                // 操作案内は一行ずつ並べるので、改行を受け付けない。
                if (id.starts_with("hud.hint.") && value.find_first_of("\r\n\t") != std::string::npos)
                {
                    throw std::runtime_error(entryPath + ": expected single-line text.");
                }
                std::wstring text;
                if (FAILED(TextRenderer::ConvertUtf8(value, text)))
                {
                    throw std::runtime_error(entryPath + ": invalid UTF-8 text. Save the file as CSV UTF-8.");
                }
                if (std::string_view(kLanguages[language]) == kActiveLanguage)
                {
                    data.Texts[index] = std::move(text);
                }
            }
        }
        for (const TextKey& entry : kTextKeys)
        {
            if (!isFound[static_cast<std::size_t>(entry.Id)])
            {
                throw std::runtime_error(std::string(kPath) + ": missing id \"" + std::string(entry.Key) + "\".");
            }
        }
        outData = std::move(data);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

// ===== 細部 =====

std::string UiTextLoader::GetEntryPath(UiTextId id)
{
    return std::string(kPath) + "." + std::string(EnumTable::Find(kTextKeys, &TextKey::Id, id).Key) + "." + kActiveLanguage;
}
