#pragma once

#include <span>
#include <string>

#include "UI/UiTextData.h"

// 本機の選択値。倍率 1、反転なし、影 -1 は作者設定を使う中性値。
struct PlayerPreferencesData
{
    // 視線基準では移動時に自動旋回する。false は Arm の水平角を使う。
    bool IsCameraViewMovementEnabled = false;
    bool IsLookXInverted = false;
    bool IsLookYInverted = false;
    bool IsMouseXInverted = false;
    bool IsMouseYInverted = false;
    float MouseSensitivity = 1.0f;
    float LookSensitivity = 1.0f;
    float MasterVolume = 1.0f;
    float BgmVolume = 1.0f;
    float SeVolume = 1.0f;
    int WindowMode = 0;
    int Resolution = 0;
    int FrameLimit = 1;
    int ShadowQuality = -1;
    // スカートの揺れ方。0 は布、1 は骨のばね。
    static constexpr int kSkirtMotionBoneSpring = 1;
    int SkirtMotion = 0;
};

enum class PreferencePage { Camera, Audio, Display, Count };

// 項目を追加するときは、データのメンバーとこの表への一行を追加する。
// 調整、表示、リセット、JSON の読書きはこの対応を共用する。
struct PreferenceBinding
{
    const char* Key;
    UiTextId LabelId;
    PreferencePage Page;
    bool PlayerPreferencesData::* Toggle = nullptr;
    float PlayerPreferencesData::* Slider = nullptr;
    int PlayerPreferencesData::* Choice = nullptr;
    std::span<const UiTextId> Choices;
};
struct PreferenceOption
{
    const PreferenceBinding* Binding = nullptr;
    float Minimum = 0.0f;
    float Maximum = 0.0f;
    float Step = 0.0f;
};

namespace PlayerPreferences
{
    constexpr int kResolutionWidths[] = {1280, 1600, 1920, 2560, 3840};
    constexpr int kResolutionHeights[] = {720, 900, 1080, 1440, 2160};
    constexpr const char* kPath = "config/player_preferences.json";
    std::span<const PreferenceBinding> GetBindings();
    const char* GetPageKey(PreferencePage page);
    bool Validate(const PlayerPreferencesData& data, std::span<const PreferenceOption> options, std::string& error);
    bool Load(PlayerPreferencesData& outData, std::span<const PreferenceOption> options, std::string& error);
    bool Save(const PlayerPreferencesData& data, std::span<const PreferenceOption> options, std::string& error);
    float GetValue(const PlayerPreferencesData& data, const PreferenceBinding& binding);
    // 作者設定を継承する選択項目(-1)を、表示と操作の基準になる authoredChoice へ展開する。
    float GetDisplayValue(const PlayerPreferencesData& data, const PreferenceBinding& binding, int authoredChoice);
    void SetValue(PlayerPreferencesData& data, const PreferenceBinding& binding, float value);
}
