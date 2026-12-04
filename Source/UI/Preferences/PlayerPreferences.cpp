#include "UI/Preferences/PlayerPreferences.h"

#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <vector>

#include "File/JsonData.h"
#include "File/JsonFile.h"

#include "File/AssetPath.h"

namespace
{
    constexpr UiTextId kWindowModeChoices[] = {UiTextId::PauseWindowed, UiTextId::PauseBorderless};
    constexpr UiTextId kResolutionChoices[] = {UiTextId::Pause720p, UiTextId::Pause900p, UiTextId::Pause1080p, UiTextId::Pause1440p, UiTextId::Pause2160p};
    static_assert(std::size(kResolutionChoices) == std::size(PlayerPreferences::kResolutionWidths));
    static_assert(std::size(kResolutionChoices) == std::size(PlayerPreferences::kResolutionHeights));
    constexpr UiTextId kFrameLimitChoices[] = {UiTextId::PauseFps30, UiTextId::PauseFps60, UiTextId::PauseFpsUnlimited};
    constexpr UiTextId kShadowChoices[] = {UiTextId::PauseOff, UiTextId::PauseLow, UiTextId::PauseStandard, UiTextId::PauseHigh};
    constexpr UiTextId kSkirtMotionChoices[] = {UiTextId::PauseCloth, UiTextId::PauseBone};
    const PreferenceBinding kBindings[] =
    {
        {"cameraViewMovement", UiTextId::PauseCameraViewMovement, PreferencePage::Camera, &PlayerPreferencesData::IsCameraViewMovementEnabled},
        {"invertLookY", UiTextId::PauseInvertLookY, PreferencePage::Camera, &PlayerPreferencesData::IsLookYInverted},
        {"invertLookX", UiTextId::PauseInvertLookX, PreferencePage::Camera, &PlayerPreferencesData::IsLookXInverted},
        {"invertMouseY", UiTextId::PauseInvertMouseY, PreferencePage::Camera, &PlayerPreferencesData::IsMouseYInverted},
        {"invertMouseX", UiTextId::PauseInvertMouseX, PreferencePage::Camera, &PlayerPreferencesData::IsMouseXInverted},
        {"mouseSensitivity", UiTextId::PauseMouseSensitivity, PreferencePage::Camera, nullptr, &PlayerPreferencesData::MouseSensitivity},
        {"lookSensitivity", UiTextId::PauseLookSensitivity, PreferencePage::Camera, nullptr, &PlayerPreferencesData::LookSensitivity},
        {"masterVolume", UiTextId::PauseMasterVolume, PreferencePage::Audio, nullptr, &PlayerPreferencesData::MasterVolume},
        {"bgmVolume", UiTextId::PauseBgmVolume, PreferencePage::Audio, nullptr, &PlayerPreferencesData::BgmVolume},
        {"seVolume", UiTextId::PauseSeVolume, PreferencePage::Audio, nullptr, &PlayerPreferencesData::SeVolume},
        {"windowMode", UiTextId::PauseWindowMode, PreferencePage::Display, nullptr, nullptr,
            &PlayerPreferencesData::WindowMode, kWindowModeChoices},
        {"resolution", UiTextId::PauseResolution, PreferencePage::Display, nullptr, nullptr,
            &PlayerPreferencesData::Resolution, kResolutionChoices},
        {"frameLimit", UiTextId::PauseFrameLimit, PreferencePage::Display, nullptr, nullptr,
            &PlayerPreferencesData::FrameLimit, kFrameLimitChoices},
        {"shadowQuality", UiTextId::PauseShadowQuality, PreferencePage::Display, nullptr, nullptr,
            &PlayerPreferencesData::ShadowQuality, kShadowChoices},
        {"skirtMotion", UiTextId::PauseSkirtMotion, PreferencePage::Display, nullptr, nullptr,
            &PlayerPreferencesData::SkirtMotion, kSkirtMotionChoices},
    };

    std::filesystem::path Resolve()
    {
        std::string path, error;
        if (!AssetPath::Resolve(PlayerPreferences::kPath, path, error))
        {
            throw std::runtime_error(error);
        }
        return std::filesystem::path(std::u8string(path.begin(), path.end()));
    }
    PlayerPreferencesData Decode(const nlohmann::json& document, std::span<const PreferenceOption> options)
    {
        const std::string context = PlayerPreferences::kPath;
        JsonData::RequireObject(document, context);
        int formatVersion = 0;
        JsonData::Read(document, "formatVersion", formatVersion, context);
        if (formatVersion != 1 && formatVersion != 2)
        {
            JsonData::Fail(context + ".formatVersion", "unsupported or missing version.");
        }
        JsonData::CheckKeys(document, {"formatVersion", "camera", "audio", "display"}, false, context);
        PlayerPreferencesData data;
        for (int index = 0; index < static_cast<int>(PreferencePage::Count); ++index)
        {
            const PreferencePage page = static_cast<PreferencePage>(index);
            const char* pageKey = PlayerPreferences::GetPageKey(page);
            if (!document.contains(pageKey))
            {
                continue;
            }
            const std::string pageContext = context + "." + pageKey;
            const nlohmann::json& values = JsonData::Object(document, pageKey, context);
            std::vector<const char*> keys;
            for (const PreferenceBinding& binding : kBindings)
            {
                if (binding.Page == page)
                {
                    keys.push_back(binding.Key);
                }
            }
            JsonData::CheckKeys(values, std::span<const char* const>(keys), false, pageContext);
            for (const PreferenceBinding& binding : kBindings)
            {
                if (binding.Page != page)
                {
                    continue;
                }
                if (binding.Toggle)
                {
                    JsonData::Read(values, binding.Key, data.*binding.Toggle, pageContext);
                }
                if (binding.Slider)
                {
                    JsonData::Read(values, binding.Key, data.*binding.Slider, pageContext);
                }
                if (binding.Choice)
                {
                    JsonData::Read(values, binding.Key, data.*binding.Choice, pageContext);
                }
            }
        }
        // 旧形式の 1080p 以上は、900p の追加で添字が一つずれる。
        if (formatVersion == 1)
        {
            if (data.Resolution < 0 || data.Resolution > 3)
            {
                JsonData::Fail(context + ".display.resolution", "value is out of range.");
            }
            if (data.Resolution > 0)
            {
                ++data.Resolution;
            }
        }
        std::string error;
        if (!PlayerPreferences::Validate(data, options, error))
        {
            throw std::runtime_error(error);
        }
        return data;
    }
}

// ===== 準備 =====

bool PlayerPreferences::Load(PlayerPreferencesData& outData, std::span<const PreferenceOption> options, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = Resolve();
        PlayerPreferencesData next;
        if (std::filesystem::exists(path))
        {
            next = Decode(JsonFile::Load(path), options);
        }
        outData = next;
        return true;
    }
    catch (const std::exception& exception) { error = std::string(kPath) + ": " + exception.what(); return false; }
}

void PlayerPreferences::SetValue(PlayerPreferencesData& data, const PreferenceBinding& binding, float value)
{
    if (binding.Toggle)
    {
        data.*binding.Toggle = value != 0.0f;
    }
    if (binding.Slider)
    {
        data.*binding.Slider = value;
    }
    if (binding.Choice)
    {
        data.*binding.Choice = static_cast<int>(value);
    }
}

// ===== 細部 =====

std::span<const PreferenceBinding> PlayerPreferences::GetBindings() { return kBindings; }

const char* PlayerPreferences::GetPageKey(PreferencePage page)
{
    switch (page)
    {
    case PreferencePage::Camera: return "camera";
    case PreferencePage::Audio: return "audio";
    case PreferencePage::Display: return "display";
    default: return "unknown";
    }
}

float PlayerPreferences::GetValue(const PlayerPreferencesData& data, const PreferenceBinding& binding)
{
    if (binding.Toggle)
    {
        if (data.*binding.Toggle)
        {
            return 1.0f;
        }
        return 0.0f;
    }
    if (binding.Slider)
    {
        return data.*binding.Slider;
    }
    if (binding.Choice)
    {
        return static_cast<float>(data.*binding.Choice);
    }
    return 0.0f;
}

float PlayerPreferences::GetDisplayValue(const PlayerPreferencesData& data, const PreferenceBinding& binding, int authoredChoice)
{
    const float value = GetValue(data, binding);
    if (binding.Choice && value < 0.0f)
    {
        return static_cast<float>(authoredChoice);
    }
    return value;
}

bool PlayerPreferences::Validate(const PlayerPreferencesData& data, std::span<const PreferenceOption> options, std::string& error)
{
    error.clear();
    for (const PreferenceOption& option : options)
    {
        if (!option.Binding)
        {
            error = "Preference binding is missing.";
            return false;
        }
        const PreferenceBinding& binding = *option.Binding;
        const float value = GetValue(data, binding);
        // -1 の選択項目は作者設定を継承する。表示時だけ現在値へ展開する。
        if ((binding.Choice == &PlayerPreferencesData::ShadowQuality ||
            binding.Choice == &PlayerPreferencesData::SkirtMotion) && value == -1.0f)
        {
            continue;
        }
        if (!std::isfinite(value) || value < option.Minimum || value > option.Maximum)
        {
            error = std::string(kPath) + "." + GetPageKey(binding.Page) + "." + binding.Key + ": value is out of range.";
            return false;
        }
    }
    return true;
}

bool PlayerPreferences::Save(const PlayerPreferencesData& data, std::span<const PreferenceOption> options, std::string& error)
{
    if (!Validate(data, options, error)) return false;

    try
    {
        const std::filesystem::path path = Resolve();
        // 読めない既存ファイルは保存操作でも上書きしない。
        if (std::filesystem::exists(path))
        {
            Decode(JsonFile::Load(path), options);
        }
        // 頁と項目は kBindings の順、つまり選択画面と同じ順で書く。
        nlohmann::ordered_json document = {{"formatVersion", 2}};
        for (const PreferenceBinding& binding : kBindings)
        {
            nlohmann::ordered_json& value = document[GetPageKey(binding.Page)][binding.Key];
            if (binding.Toggle)
            {
                value = data.*binding.Toggle;
            }
            if (binding.Slider)
            {
                value = JsonData::Number(data.*binding.Slider);
            }
            if (binding.Choice)
            {
                value = data.*binding.Choice;
            }
        }
        JsonFile::Save(path, document);
        error.clear();
        return true;
    }
    catch (const std::exception& exception) { error = std::string(kPath) + ": " + exception.what(); return false; }
}
