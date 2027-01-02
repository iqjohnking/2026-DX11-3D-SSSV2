#include "Core/Preferences/PlayerPreferences.h"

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
        {"autoTurnSpeed", UiTextId::PauseAutoTurnSpeed, PreferencePage::Camera, nullptr, &PlayerPreferencesData::AutoTurnSpeed},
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
    constexpr const char* kNoInput = "none";
    constexpr const char* kDeviceKeys[] = {"keyboard", "mouse", "gamepad"};
    static_assert(std::size(kDeviceKeys) == static_cast<std::size_t>(BindingDevice::Count));

    // 防御がまだ無かった頃のファイルでは、防御の既定の入力を別の操作が使っていることがある。
    // 重なったままだとファイル全体が無効になるため、未実装の「調べる」は譲り、それ以外なら防御を未割り当てにする。
    void ResolveMissingGuard(ControlBindingsData& data)
    {
        for (int index = 0; index < static_cast<int>(BindingDevice::Count); ++index)
        {
            const BindingDevice device = static_cast<BindingDevice>(index);
            const std::uint32_t value = data.Get(RebindableAction::Guard, device);
            if (value == 0) continue;

            for (const ControlBindings::ActionInfo& other : ControlBindings::GetActions())
            {
                // 組み合わせの操作は単独のボタンと重ならない。
                const bool isCombo = device == BindingDevice::Gamepad && other.IsGamepadCombo;
                if (other.Action == RebindableAction::Guard || isCombo || data.Get(other.Action, device) != value) continue;

                const bool isInteract = other.Action == RebindableAction::Interact;
                data.Set(isInteract ? RebindableAction::Interact : RebindableAction::Guard, device, 0);
            }
        }
    }

    // 書かれていない操作と列は既定値のまま。値は入力の名前か "none"。
    ControlBindingsData DecodeControls(const nlohmann::json& controls, const std::string& context)
    {
        std::vector<const char*> actionKeys;
        for (const ControlBindings::ActionInfo& info : ControlBindings::GetActions())
        {
            actionKeys.push_back(info.Key);
        }
        JsonData::CheckKeys(controls, std::span<const char* const>(actionKeys), false, context);
        ControlBindingsData data = ControlBindings::GetDefaults();
        for (const ControlBindings::ActionInfo& info : ControlBindings::GetActions())
        {
            if (!controls.contains(info.Key)) continue;

            const std::string actionContext = context + "." + info.Key;
            const nlohmann::json& devices = JsonData::Object(controls, info.Key, context);
            JsonData::CheckKeys(devices, kDeviceKeys, false, actionContext);
            for (int index = 0; index < static_cast<int>(BindingDevice::Count); ++index)
            {
                const BindingDevice device = static_cast<BindingDevice>(index);
                const char* deviceKey = ControlBindings::GetDeviceKey(device);
                if (!devices.contains(deviceKey)) continue;

                std::string name;
                JsonData::Read(devices, deviceKey, name, actionContext);
                const std::optional<std::uint32_t> value = (name == kNoInput) ? std::optional<std::uint32_t>(0u) : ControlBindings::FindValue(device, name);
                if (!value)
                {
                    JsonData::Fail(actionContext + "." + deviceKey, "unknown input \"" + name + "\".");
                }
                data.Set(info.Action, device, *value);
            }
        }
        if (!controls.contains(ControlBindings::GetAction(RebindableAction::Guard).Key))
        {
            ResolveMissingGuard(data);
        }
        return data;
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
        JsonData::CheckKeys(document, {"formatVersion", "camera", "audio", "display", "controls"}, false, context);
        PlayerPreferencesData data;
        for (int index = 0; index < static_cast<int>(PreferencePage::Count); ++index)
        {
            const PreferencePage page = static_cast<PreferencePage>(index);
            const char* pageKey = PlayerPreferences::GetPageKey(page);
            if (page == PreferencePage::Controls || !document.contains(pageKey))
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
        if (document.contains("controls"))
        {
            data.Controls = DecodeControls(JsonData::Object(document, "controls", context), context + ".controls");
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

    // 読めない既存ファイルは消さず、名前を変えて残す。同じ名前のままだと、以後の保存が全て失敗する。
    void SetAsideUnreadableFile(const std::filesystem::path& path, std::span<const PreferenceOption> options)
    {
        if (!std::filesystem::exists(path)) return;

        try
        {
            Decode(JsonFile::Load(path), options);
        }
        catch (const std::exception&)
        {
            std::filesystem::path unreadable = path;
            unreadable += L".unreadable";
            std::filesystem::rename(path, unreadable);
        }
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
    case PreferencePage::Controls: return "controls";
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
    return ControlBindings::Validate(data.Controls, std::string(kPath) + ".controls", error);
}

bool PlayerPreferences::Save(const PlayerPreferencesData& data, std::span<const PreferenceOption> options, std::string& error)
{
    if (!Validate(data, options, error)) return false;

    try
    {
        const std::filesystem::path path = Resolve();
        SetAsideUnreadableFile(path, options);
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
        nlohmann::ordered_json& controls = document["controls"];
        for (const ControlBindings::ActionInfo& info : ControlBindings::GetActions())
        {
            for (int index = 0; index < static_cast<int>(BindingDevice::Count); ++index)
            {
                const BindingDevice device = static_cast<BindingDevice>(index);
                const char* name = ControlBindings::FindName(device, data.Controls.Get(info.Action, device));
                controls[info.Key][ControlBindings::GetDeviceKey(device)] = name ? name : kNoInput;
            }
        }
        JsonFile::Save(path, document);
        error.clear();
        return true;
    }
    catch (const std::exception& exception) { error = std::string(kPath) + ": " + exception.what(); return false; }
}
