#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

enum class InputAction;

/// プレイヤーが割り当てを変えられる操作。並びは設定画面の行の順。
enum class RebindableAction
{
    LightAttack, HeavyAttack, Dash, Jump, LockOn, Guard,
    Interact, CameraReset, Walk,
    DroneFire,
    ComboModifier, SelfDestruct, DroneProgram,
    Count
};

/// 割り当ての列。値はキーボードが仮想キー、マウスとゲームパッドが GameInput のボタン値。0 は未割り当て。
enum class BindingDevice { Keyboard, Mouse, Gamepad, Count };

struct ControlBindingsData
{
    std::array<std::array<std::uint32_t, static_cast<std::size_t>(BindingDevice::Count)>,
        static_cast<std::size_t>(RebindableAction::Count)> Values{};

    std::uint32_t Get(RebindableAction action, BindingDevice device) const
    {
        return Values[static_cast<std::size_t>(action)][static_cast<std::size_t>(device)];
    }
    void Set(RebindableAction action, BindingDevice device, std::uint32_t value)
    {
        Values[static_cast<std::size_t>(action)][static_cast<std::size_t>(device)] = value;
    }
};

/// 変更できる操作の一覧、既定値、割り当てられる入力と、入れ替えの規則。
namespace ControlBindings
{
    struct ActionInfo
    {
        RebindableAction Action;
        InputAction Input;
        // 設定ファイルのキー。
        const char* Key;
        std::array<std::uint32_t, static_cast<std::size_t>(BindingDevice::Count)> Defaults;
        // ゲームパッドは ComboModifier を押しながらの組み合わせ。ここには後のボタンだけを持つ。
        bool IsGamepadCombo;
        // ゲームパッドの割り当てがないか固定で、変えられない。
        bool IsGamepadLocked;
        // 動作がまだない。設定画面では灰色で出し、変えられない。
        bool IsUnimplemented = false;
        // ゲームパッドだけの操作。キーボードとマウスの割り当てはなく、変えられない。
        bool IsGamepadOnly = false;
        // ゲームパッドで同時に押す固定の二つのボタン。押す順は問わない。0 はなし。
        std::array<std::uint32_t, 2> FixedGamepadChord{};
    };
    /// 割り当てられる入力。Name は設定ファイルの値と、操作アイコンの画像名に使う。
    struct InputName
    {
        std::uint32_t Value;
        const char* Name;
    };
    enum class AssignResult { Unchanged, Assigned, Swapped, Reserved };

    // トリガーはアナログ値をしきい値で押下とみなす。値は GameInput のトリガーボタン。
    constexpr std::uint32_t kGamepadLeftTrigger = 0x00010000;
    constexpr std::uint32_t kGamepadRightTrigger = 0x00020000;

    std::span<const ActionInfo> GetActions();
    /// 設定ファイルで列を表すキー。
    const char* GetDeviceKey(BindingDevice device);
    const ActionInfo& GetAction(RebindableAction action);
    /// 操作に対応する変更可能な操作。なければ nullopt。
    std::optional<RebindableAction> Find(InputAction input);
    ControlBindingsData GetDefaults();
    bool IsEditable(RebindableAction action, BindingDevice device);
    std::span<const InputName> GetInputs(BindingDevice device);
    /// 割り当てられる入力の名前。表にない値は nullptr。
    const char* FindName(BindingDevice device, std::uint32_t value);
    std::optional<std::uint32_t> FindValue(BindingDevice device, std::string_view name);
    /// 固定の操作が使う入力か、組み合わせの二つのボタンが同じになる入力なら true。割り当てを断る。
    bool IsReserved(const ControlBindingsData& data, RebindableAction action, BindingDevice device, std::uint32_t value);
    /// 割り当てる。同じ列で同じ入力を使う別の操作があれば入れ替え、outSwapped にその操作を返す。断ったときは data を変えない。
    AssignResult Assign(ControlBindingsData& data, RebindableAction action, BindingDevice device, std::uint32_t value,
        RebindableAction& outSwapped);
    /// 表にない値、固定の入力、同じ列の重複を検出する。context は誤りの位置。
    bool Validate(const ControlBindingsData& data, const std::string& context, std::string& error);
}
