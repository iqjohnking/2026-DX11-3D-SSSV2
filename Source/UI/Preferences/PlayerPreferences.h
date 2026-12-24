#pragma once

#include <span>
#include <string>

#include "Input/ControlBindings.h"
#include "UI/UiTextData.h"

/// この環境で保存するプレイヤー設定。感度、自動旋回の速さ、音量の既定値は 1、入力の反転は無効、影の品質はステージ側の既定設定に従う。
struct PlayerPreferencesData
{
    // true はカメラの視線を移動の基準にする。false は Arm の水平角を使う。
    bool IsCameraViewMovementEnabled = false;
    // 移動中の自動旋回の速さの倍率。0 で自動旋回しない。
    float AutoTurnSpeed = 1.0f;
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
    ControlBindingsData Controls = ControlBindings::GetDefaults();
};

// Controls は kBindings の項目を持たず、操作の割り当てを表で編集する。
enum class PreferencePage { Camera, Audio, Display, Controls, Count };

/// 設定項目のキー、表示名、ページとデータのメンバーを対応付ける。kBindings の各項目を調整、表示、リセットと JSON の読み書きで共用する。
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
/// 一時停止メニューが検証と調整に使う項目の範囲と刻み。
struct PreferenceOption
{
    const PreferenceBinding* Binding = nullptr;
    float Minimum = 0.0f;
    float Maximum = 0.0f;
    float Step = 0.0f;
};

/// プレイヤー設定の検証、読み書きと、項目ごとの値の変換を行う。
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
    /// 選択項目の保存値が負なら、表示と操作の基準値 authoredChoice を返す。設定の保存値は変更しない。
    float GetDisplayValue(const PlayerPreferencesData& data, const PreferenceBinding& binding, int authoredChoice);
    void SetValue(PlayerPreferencesData& data, const PreferenceBinding& binding, float value);
}
