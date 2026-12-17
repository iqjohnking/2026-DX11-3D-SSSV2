/// @file
/// @brief 表示文の JSON を読み、メニューと HUD が使う識別子へ対応付ける。

#include "UI/UiTextData.h"

#include <exception>
#include <iterator>
#include <string_view>
#include <utility>

#include "File/JsonData.h"

#include "Graphics/Text/TextRenderer.h"

namespace
{
    constexpr const char* kPath = "assets/settings/ui_text.json";
    constexpr const char* kLanguages[] = {"en", "ja", "zh-TW"};
    constexpr const char* kActiveLanguage = "ja";

    // UiTextId と同じ順に並べる。
    constexpr const char* kTextIds[] =
    {
        "pause.photo",
        "pause.options",
        "pause.main.resume",
        "pause.main.returnToTitle",
        "pause.page.camera",
        "pause.page.audio",
        "pause.page.display",
        "pause.choice.off",
        "pause.choice.on",
        "pause.choice.shadow.low",
        "pause.choice.shadow.standard",
        "pause.choice.shadow.high",
        "pause.choice.skirt.cloth",
        "pause.choice.skirt.bone",
        "prompt.start",
        "prompt.move",
        "prompt.height",
        "prompt.look",
        "prompt.toggleHud",
        "prompt.back",
        "prompt.backOrPause",
        "prompt.select",
        "prompt.selectDirections",
        "prompt.adjust",
        "prompt.changeTab",
        "prompt.resetItem",
        "prompt.resetTab",
        "prompt.confirm",
        "prompt.returnToTitle",
        "prompt.loadErrorReturnToTitle",
        "prompt.viewResult",
        "prompt.retry",
        "prompt.holdToSkip",
        "pause.confirm.resetPage",
        "pause.confirm.returnToTitle",
        "pause.confirm.resetItem",
        "pause.confirm.yes",
        "pause.confirm.no",
        "pause.setting.cameraViewMovement",
        "pause.setting.invertLookY",
        "pause.setting.invertLookX",
        "pause.setting.invertMouseY",
        "pause.setting.invertMouseX",
        "pause.setting.mouseSensitivity",
        "pause.setting.lookSensitivity",
        "pause.setting.masterVolume",
        "pause.setting.bgmVolume",
        "pause.setting.seVolume",
        "pause.setting.windowMode",
        "pause.setting.resolution",
        "pause.choice.windowed",
        "pause.choice.borderless",
        "pause.choice.720p",
        "pause.choice.900p",
        "pause.choice.1080p",
        "pause.choice.1440p",
        "pause.choice.2160p",
        "pause.setting.frameLimit",
        "pause.choice.fps30",
        "pause.choice.fps60",
        "pause.choice.fpsUnlimited",
        "pause.setting.shadowQuality",
        "pause.setting.skirtMotion",
        "hud.health.label",
        "hud.justEvade",
        "hud.justEvadeCounterReady",
        "pause.page.controls",
        "pause.controls.keyboard",
        "pause.controls.mouse",
        "pause.controls.gamepad",
        "pause.controls.group.combat",
        "pause.controls.group.general",
        "pause.controls.group.drone",
        "pause.controls.group.combo",
        "pause.controls.group.fixed",
        "pause.controls.lightAttack",
        "pause.controls.heavyAttack",
        "pause.controls.dash",
        "pause.controls.jump",
        "pause.controls.lockOn",
        "pause.controls.selfDestruct",
        "pause.controls.interact",
        "pause.controls.cameraReset",
        "pause.controls.walk",
        "pause.controls.droneFire",
        "pause.controls.comboModifier",
        "pause.controls.droneProgram",
        "pause.controls.move",
        "pause.controls.look",
        "pause.controls.waiting",
        "pause.controls.swapped",
        "pause.controls.reserved",
        "prompt.changeBinding",
        "prompt.cancel",
    };
    static_assert(std::size(kTextIds) == static_cast<std::size_t>(UiTextId::Count));
}

// ===== 準備 =====

bool UiTextLoader::Load(UiTextData& outData, std::string& error)
{
    error.clear();
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(kPath);
        int version = 0;
        JsonData::Read(document, "formatVersion", version, kPath);
        const bool isLegacy = version == 1;
        if (!isLegacy)
        {
            JsonData::RequireFormatVersion(document, 2, kPath);
        }
        JsonData::CheckKeys(document, {"formatVersion", "texts"}, true, kPath);
        const std::string textsPath = std::string(kPath) + ".texts";
        const nlohmann::json& texts = JsonData::Object(document, "texts", kPath);
        JsonData::CheckKeys(texts, std::span<const char* const>(kTextIds), !isLegacy, textsPath);

        UiTextData data;
        for (std::size_t index = 0; index < std::size(kTextIds); ++index)
        {
            const char* id = kTextIds[index];
            if (isLegacy && index == static_cast<std::size_t>(UiTextId::HudJustEvadeCounterReady) && !texts.contains(id)) continue;

            const std::string entryPath = textsPath + "." + id;
            const nlohmann::json& entry = JsonData::Object(texts, id, textsPath);
            JsonData::CheckKeys(entry, std::span<const char* const>(kLanguages), true, entryPath);
            for (const char* language : kLanguages)
            {
                std::string value;
                JsonData::Read(entry, language, value, entryPath);
                if (value.find_first_not_of(" \t\r\n") == std::string::npos)
                {
                    JsonData::Fail(entryPath + "." + language, "expected non-empty text.");
                }
                if (std::string_view(language) == kActiveLanguage &&
                    FAILED(TextRenderer::ConvertUtf8(value, data.Texts[index])))
                {
                    JsonData::Fail(entryPath + "." + language, "invalid UTF-8 text.");
                }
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
    return std::string(kPath) + ".texts." + kTextIds[static_cast<std::size_t>(id)] + "." + kActiveLanguage;
}
