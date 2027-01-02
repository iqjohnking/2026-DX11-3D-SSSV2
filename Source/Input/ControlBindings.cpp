#include "Input/ControlBindings.h"

#include <algorithm>
#include <iterator>

#include <Windows.h>

#include "Input/InputActions.h"

namespace
{
    using ControlBindings::ActionInfo;
    using ControlBindings::InputName;

    constexpr std::uint32_t kNone = 0;
    // GameInput のボタン値。ヘッダーを広げないよう数値で持つ。
    constexpr std::uint32_t kPadView = 0x00000002;
    constexpr std::uint32_t kPadA = 0x00000004;
    constexpr std::uint32_t kPadB = 0x00000008;
    constexpr std::uint32_t kPadX = 0x00000010;
    constexpr std::uint32_t kPadY = 0x00000020;
    constexpr std::uint32_t kPadDPadUp = 0x00000040;
    constexpr std::uint32_t kPadDPadDown = 0x00000080;
    constexpr std::uint32_t kPadDPadLeft = 0x00000100;
    constexpr std::uint32_t kPadDPadRight = 0x00000200;
    constexpr std::uint32_t kPadLeftShoulder = 0x00000400;
    constexpr std::uint32_t kPadRightShoulder = 0x00000800;
    constexpr std::uint32_t kPadLeftThumbstick = 0x00001000;
    constexpr std::uint32_t kPadRightThumbstick = 0x00002000;
    constexpr std::uint32_t kMouseLeft = 0x00000001;
    constexpr std::uint32_t kMouseRight = 0x00000002;
    constexpr std::uint32_t kMouseMiddle = 0x00000004;
    constexpr std::uint32_t kMouseButton4 = 0x00000008;
    constexpr std::uint32_t kMouseButton5 = 0x00000010;

    // 既定値はキーボード、マウス、ゲームパッドの順。
    constexpr ActionInfo kActions[] =
    {
        {RebindableAction::LightAttack, InputAction::LightAttack, "lightAttack", {'H', kMouseLeft, kPadX}, false, false},
        {RebindableAction::HeavyAttack, InputAction::HeavyAttack, "heavyAttack", {'U', kMouseRight, kPadY}, false, false},
        {RebindableAction::Dash, InputAction::Dash, "dash", {VK_SHIFT, kNone, ControlBindings::kGamepadRightTrigger}, false, false},
        {RebindableAction::Jump, InputAction::Jump, "jump", {VK_SPACE, kNone, kPadA}, false, false},
        {RebindableAction::LockOn, InputAction::LockOn, "lockOn", {'Q', kNone, ControlBindings::kGamepadLeftTrigger}, false, false},
        {RebindableAction::Guard, InputAction::Guard, "guard", {'G', kNone, kPadB}, false, false},
        {RebindableAction::Interact, InputAction::Interact, "interact", {'F', kNone, kNone}, false, false},
        {RebindableAction::CameraReset, InputAction::CameraReset, "cameraReset", {'C', kMouseMiddle, kPadRightThumbstick}, false, false},
        {RebindableAction::Walk, InputAction::Walk, "walk", {VK_CONTROL, kNone, kNone}, false, true},
        {RebindableAction::DroneFire, InputAction::PodFireToggle, "droneFire", {'E', kNone, kPadLeftShoulder}, false, false},
        {RebindableAction::ComboModifier, InputAction::GamepadCombo, "comboModifier", {kNone, kNone, kPadRightShoulder}, false, false, false, true},
        {RebindableAction::SelfDestruct, InputAction::SelfDestruct, "selfDestruct", {'B', kNone, kPadRightThumbstick}, true, false, true},
        {RebindableAction::DroneProgram, InputAction::PodProgram, "droneProgram", {'R', kNone, kPadY}, true, false},
    };
    static_assert(std::size(kActions) == static_cast<std::size_t>(RebindableAction::Count));

    // 名前は素材包の画像名（key-<名前>.png）と同じ。Esc と F キーは固定の操作に使うので含めない。
    constexpr InputName kKeyboardInputs[] =
    {
        {'A', "a"}, {'B', "b"}, {'C', "c"}, {'D', "d"}, {'E', "e"}, {'F', "f"}, {'G', "g"}, {'H', "h"}, {'I', "i"},
        {'J', "j"}, {'K', "k"}, {'L', "l"}, {'M', "m"}, {'N', "n"}, {'O', "o"}, {'P', "p"}, {'Q', "q"}, {'R', "r"},
        {'S', "s"}, {'T', "t"}, {'U', "u"}, {'V', "v"}, {'W', "w"}, {'X', "x"}, {'Y', "y"}, {'Z', "z"},
        {'0', "0"}, {'1', "1"}, {'2', "2"}, {'3', "3"}, {'4', "4"}, {'5', "5"}, {'6', "6"}, {'7', "7"}, {'8', "8"}, {'9', "9"},
        {VK_SPACE, "space"}, {VK_RETURN, "enter"}, {VK_TAB, "tab"}, {VK_SHIFT, "shift"}, {VK_CONTROL, "ctrl"}, {VK_MENU, "alt"},
        {VK_CAPITAL, "caps"}, {VK_BACK, "backspace"}, {VK_DELETE, "del"}, {VK_INSERT, "ins"}, {VK_HOME, "home"}, {VK_END, "end"},
        {VK_PRIOR, "pgup"}, {VK_NEXT, "pgdn"}, {VK_UP, "arrow-up"}, {VK_DOWN, "arrow-down"}, {VK_LEFT, "arrow-left"},
        {VK_RIGHT, "arrow-right"}, {VK_OEM_COMMA, "comma"}, {VK_OEM_PERIOD, "dot"}, {VK_OEM_2, "forward-slash"},
        {VK_OEM_1, "semi-colon"}, {VK_OEM_7, "quote"}, {VK_OEM_4, "bracket-open"}, {VK_OEM_6, "bracket-close"},
        {VK_OEM_5, "backward-slash"}, {VK_OEM_MINUS, "hyphen"}, {VK_OEM_PLUS, "equals"}, {VK_OEM_3, "tilde"},
    };
    constexpr InputName kMouseInputs[] =
    {
        {kMouseLeft, "left"}, {kMouseRight, "right"}, {kMouseMiddle, "middle"}, {kMouseButton4, "g1"}, {kMouseButton5, "g2"},
    };
    // + は暫停と取り消しに使うので含めない。
    constexpr InputName kGamepadInputs[] =
    {
        {kPadA, "a"}, {kPadB, "b"}, {kPadX, "x"}, {kPadY, "y"}, {kPadLeftShoulder, "lb"},
        {kPadRightShoulder, "rb"}, {ControlBindings::kGamepadLeftTrigger, "lt"},
        {ControlBindings::kGamepadRightTrigger, "rt"}, {kPadLeftThumbstick, "l3"}, {kPadRightThumbstick, "r3"},
        {kPadView, "minus"}, {kPadDPadUp, "dpadUp"}, {kPadDPadDown, "dpadDown"}, {kPadDPadLeft, "dpadLeft"},
        {kPadDPadRight, "dpadRight"},
    };
    // 移動・視点・特殊技 1・道具が使うキー。
    constexpr std::uint32_t kReservedKeys[] = {'W', 'A', 'S', 'D', 'I', 'J', 'K', 'L', 'T', '1', '2', '3', '4'};
    // 十字キーは道具。
    constexpr std::uint32_t kReservedGamepad[] = {kPadDPadUp, kPadDPadDown, kPadDPadLeft, kPadDPadRight};
    // 組み合わせボタン + X は特殊技 1。
    constexpr std::uint32_t kReservedGamepadCombo = kPadX;

    template <std::size_t N>
    bool Contains(const std::uint32_t (&values)[N], std::uint32_t value)
    {
        return std::find(std::begin(values), std::end(values), value) != std::end(values);
    }

    // ゲームパッドは単独と組み合わせで別の入力になる。両方が同じ種類なら重複を比べる。
    bool IsSameGroup(RebindableAction first, RebindableAction second, BindingDevice device)
    {
        return device != BindingDevice::Gamepad ||
            ControlBindings::GetAction(first).IsGamepadCombo == ControlBindings::GetAction(second).IsGamepadCombo;
    }
}

std::span<const ActionInfo> ControlBindings::GetActions() { return kActions; }

const char* ControlBindings::GetDeviceKey(BindingDevice device)
{
    switch (device)
    {
    case BindingDevice::Keyboard: return "keyboard";
    case BindingDevice::Mouse: return "mouse";
    default: return "gamepad";
    }
}

const ActionInfo& ControlBindings::GetAction(RebindableAction action)
{
    return kActions[static_cast<std::size_t>(action)];
}

std::optional<RebindableAction> ControlBindings::Find(InputAction input)
{
    for (const ActionInfo& info : kActions)
    {
        if (info.Input == input) return info.Action;
    }
    return std::nullopt;
}

ControlBindingsData ControlBindings::GetDefaults()
{
    ControlBindingsData data;
    for (const ActionInfo& info : kActions)
    {
        data.Values[static_cast<std::size_t>(info.Action)] = info.Defaults;
    }
    return data;
}

bool ControlBindings::IsEditable(RebindableAction action, BindingDevice device)
{
    const ActionInfo& info = GetAction(action);
    return (device == BindingDevice::Gamepad) ? !info.IsGamepadLocked : !info.IsGamepadOnly;
}

std::span<const InputName> ControlBindings::GetInputs(BindingDevice device)
{
    switch (device)
    {
    case BindingDevice::Keyboard: return kKeyboardInputs;
    case BindingDevice::Mouse: return kMouseInputs;
    default: return kGamepadInputs;
    }
}

const char* ControlBindings::FindName(BindingDevice device, std::uint32_t value)
{
    for (const InputName& input : GetInputs(device))
    {
        if (input.Value == value) return input.Name;
    }
    return nullptr;
}

std::optional<std::uint32_t> ControlBindings::FindValue(BindingDevice device, std::string_view name)
{
    for (const InputName& input : GetInputs(device))
    {
        if (name == input.Name) return input.Value;
    }
    return std::nullopt;
}

bool ControlBindings::IsReserved(const ControlBindingsData& data, RebindableAction action, BindingDevice device, std::uint32_t value)
{
    switch (device)
    {
    case BindingDevice::Keyboard: return Contains(kReservedKeys, value);
    case BindingDevice::Mouse: return false;
    default: break;
    }
    if (Contains(kReservedGamepad, value)) return true;

    // 組み合わせボタンと後のボタンが同じだと押せない。
    if (GetAction(action).IsGamepadCombo)
    {
        return value == kReservedGamepadCombo || value == data.Get(RebindableAction::ComboModifier, device);
    }
    if (action != RebindableAction::ComboModifier) return false;

    return value == kReservedGamepadCombo || std::any_of(std::begin(kActions), std::end(kActions),
        [&](const ActionInfo& info) { return info.IsGamepadCombo && data.Get(info.Action, device) == value; });
}

ControlBindings::AssignResult ControlBindings::Assign(ControlBindingsData& data, RebindableAction action, BindingDevice device,
    std::uint32_t value, RebindableAction& outSwapped)
{
    if (!IsEditable(action, device) || !FindName(device, value) || IsReserved(data, action, device, value)) return AssignResult::Reserved;

    const std::uint32_t previous = data.Get(action, device);
    if (previous == value) return AssignResult::Unchanged;

    for (const ActionInfo& other : kActions)
    {
        if (other.Action == action || !IsEditable(other.Action, device) || !IsSameGroup(action, other.Action, device) ||
            data.Get(other.Action, device) != value)
        {
            continue;
        }
        // 組み合わせボタンを単独の操作と入れ替えるとき、渡す入力が使えなければ断る。
        if (other.Action == RebindableAction::ComboModifier && (previous == kNone || IsReserved(data, other.Action, device, previous)))
        {
            return AssignResult::Reserved;
        }
        data.Set(action, device, value);
        data.Set(other.Action, device, previous);
        outSwapped = other.Action;
        return AssignResult::Swapped;
    }
    data.Set(action, device, value);
    return AssignResult::Assigned;
}

bool ControlBindings::Validate(const ControlBindingsData& data, const std::string& context, std::string& error)
{
    for (const ActionInfo& info : kActions)
    {
        for (int index = 0; index < static_cast<int>(BindingDevice::Count); ++index)
        {
            const BindingDevice device = static_cast<BindingDevice>(index);
            const std::uint32_t value = data.Get(info.Action, device);
            const std::string path = context + "." + info.Key + "." + GetDeviceKey(device);
            if (value == kNone)
            {
                // 組み合わせボタンがないと、組み合わせの操作が単独のボタンで出てしまう。
                if (info.Action != RebindableAction::ComboModifier || device != BindingDevice::Gamepad) continue;
                error = path + ": the combo button must be assigned.";
                return false;
            }
            if (!IsEditable(info.Action, device) || !FindName(device, value) || IsReserved(data, info.Action, device, value))
            {
                error = path + ": this input cannot be assigned.";
                return false;
            }
            for (const ActionInfo& other : kActions)
            {
                if (&other < &info && IsSameGroup(info.Action, other.Action, device) && data.Get(other.Action, device) == value)
                {
                    error = path + ": already used by " + other.Key + ".";
                    return false;
                }
            }
        }
    }
    error.clear();
    return true;
}
