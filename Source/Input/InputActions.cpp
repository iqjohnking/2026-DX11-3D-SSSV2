#include "Input/InputActions.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Input/InputManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kStickDeadZone = 0.08f;
    constexpr float kTriggerThreshold = 0.5f;
    // スティックを離した時のバネの戻りで、逆向きに一瞬入る入力を捨てる（左右とも）。
    // 大きく倒した（kSnapbackHighTilt 超）直後の kSnapbackSeconds の間、ほぼ逆向きの入力は 0 にする。
    constexpr float kSnapbackHighTilt = 0.7f;
    constexpr float kSnapbackSeconds = 0.035f;
    constexpr float kSnapbackOppositeDot = -0.5f;

    // 変更できない操作の割り当て。変更できる操作は ControlBindings の表とプレイヤー設定から読む。
    struct FixedKeyBinding
    {
        InputAction Action;
        std::uint8_t Key;
    };
    constexpr FixedKeyBinding kFixedKeyBindings[] =
    {
        {InputAction::UseItem, '1'}, {InputAction::ToggleLight, '2'},
        {InputAction::ItemSlotLeft, '3'}, {InputAction::ItemSlotRight, '4'},
    };
    constexpr InputAPI::GameInputGamepadButtons kNoGamepadButton = static_cast<InputAPI::GameInputGamepadButtons>(0);
    struct FixedGamepadBinding
    {
        InputAction Action;
        InputAPI::GameInputGamepadButtons Button;
    };
    constexpr FixedGamepadBinding kFixedGamepadBindings[] =
    {
        {InputAction::UseItem, InputAPI::GameInputGamepadDPadUp},
        {InputAction::ToggleLight, InputAPI::GameInputGamepadDPadDown},
        {InputAction::ItemSlotLeft, InputAPI::GameInputGamepadDPadLeft},
        {InputAction::ItemSlotRight, InputAPI::GameInputGamepadDPadRight},
    };
    // ポーズとメニュー操作。読取と !input(HintName) の提示が同じ表を見る。各列の先頭を提示に使い、0 は未使用。
    struct MenuBinding
    {
        InputAction Action;
        const char* HintName;
        std::array<std::uint8_t, 2> Keys;
        std::array<InputAPI::GameInputGamepadButtons, 2> Buttons;
    };
    constexpr MenuBinding kMenuBindings[] =
    {
        {InputAction::Pause, "pause", {VK_ESCAPE, 0}, {InputAPI::GameInputGamepadMenu, kNoGamepadButton}},
        {InputAction::Quit, "quit", {VK_ESCAPE, 0}, {kNoGamepadButton, kNoGamepadButton}},
        {InputAction::MenuUp, "menuUp", {VK_UP, 'W'}, {InputAPI::GameInputGamepadDPadUp, kNoGamepadButton}},
        {InputAction::MenuDown, "menuDown", {VK_DOWN, 'S'}, {InputAPI::GameInputGamepadDPadDown, kNoGamepadButton}},
        {InputAction::MenuLeft, "menuLeft", {VK_LEFT, 'A'}, {InputAPI::GameInputGamepadDPadLeft, kNoGamepadButton}},
        {InputAction::MenuRight, "menuRight", {VK_RIGHT, 'D'}, {InputAPI::GameInputGamepadDPadRight, kNoGamepadButton}},
        {InputAction::MenuConfirm, "menuConfirm", {VK_RETURN, 0}, {InputAPI::GameInputGamepadA, kNoGamepadButton}},
        // Esc はポーズと重なる。PauseMenu がサブページでは戻るを優先する。
        {InputAction::MenuBack, "menuBack", {VK_ESCAPE, 0}, {InputAPI::GameInputGamepadB, kNoGamepadButton}},
        {InputAction::MenuPreviousPage, "menuPreviousPage", {'Q', 0}, {InputAPI::GameInputGamepadLeftShoulder, kNoGamepadButton}},
        {InputAction::MenuNextPage, "menuNextPage", {'E', 0}, {InputAPI::GameInputGamepadRightShoulder, kNoGamepadButton}},
        {InputAction::MenuResetItem, "menuResetItem", {'R', 0}, {InputAPI::GameInputGamepadY, kNoGamepadButton}},
        {InputAction::MenuResetPage, "menuResetPage", {'T', 0}, {InputAPI::GameInputGamepadX, kNoGamepadButton}},
        // 決定と同じ割り当てを長押しする。
        {InputAction::CutsceneSkip, "cutsceneSkip", {VK_RETURN, 0}, {InputAPI::GameInputGamepadA, kNoGamepadButton}},
        {InputAction::MenuToggleHud, "menuToggleHud", {'H', 0}, {InputAPI::GameInputGamepadY, kNoGamepadButton}},
    };
    // 複数の操作を 1 つの提示にまとめる名前。画像は各操作の割り当てから求める。
    struct CombinedHint
    {
        const char* Name;
        std::array<InputAction, 4> Actions;
        std::size_t Count;
    };
    constexpr CombinedHint kCombinedHints[] =
    {
        {"menuVertical", {InputAction::MenuUp, InputAction::MenuDown}, 2},
        {"menuHorizontal", {InputAction::MenuLeft, InputAction::MenuRight}, 2},
        {"menuDirections", {InputAction::MenuUp, InputAction::MenuDown, InputAction::MenuLeft, InputAction::MenuRight}, 4},
    };
    // 自由カメラのアナログ操作。Update の WASD・Q/E・右ドラッグとスティック・トリガーに合わせる。
    struct AnalogHint
    {
        const char* Name;
        InputHint Hint;
    };
    const AnalogHint kAnalogHints[] =
    {
        {"cameraMove", {{KeyboardMouseControl::Wasd}, 1, {GamepadControl::LeftStick}, 1}},
        {"cameraHeight", {{KeyboardMouseControl::Q, KeyboardMouseControl::E}, 2, {GamepadControl::ZL, GamepadControl::ZR}, 2}},
        {"cameraLook", {{KeyboardMouseControl::MouseRight}, 1, {GamepadControl::RightStick}, 1}},
    };

    std::optional<KeyboardMouseControl> ToKeyboardMouseControl(std::uint8_t key)
    {
        switch (key)
        {
        case VK_RETURN: return KeyboardMouseControl::Enter;
        case VK_ESCAPE: return KeyboardMouseControl::Escape;
        case VK_UP: return KeyboardMouseControl::ArrowUp;
        case VK_DOWN: return KeyboardMouseControl::ArrowDown;
        case VK_LEFT: return KeyboardMouseControl::ArrowLeft;
        case VK_RIGHT: return KeyboardMouseControl::ArrowRight;
        case 'Q': return KeyboardMouseControl::Q;
        case 'E': return KeyboardMouseControl::E;
        case 'R': return KeyboardMouseControl::R;
        case 'T': return KeyboardMouseControl::T;
        case 'H': return KeyboardMouseControl::H;
        case VK_SPACE: return KeyboardMouseControl::Space;
        case VK_SHIFT: return KeyboardMouseControl::Shift;
        default: return std::nullopt;
        }
    }

    // 十字キーは単独方向の画像がないので、組み合わせで 1 枚にする。
    std::optional<GamepadControl> ToGamepadControl(std::uint32_t buttons)
    {
        constexpr std::uint32_t kUp = InputAPI::GameInputGamepadDPadUp;
        constexpr std::uint32_t kDown = InputAPI::GameInputGamepadDPadDown;
        constexpr std::uint32_t kLeft = InputAPI::GameInputGamepadDPadLeft;
        constexpr std::uint32_t kRight = InputAPI::GameInputGamepadDPadRight;
        switch (buttons)
        {
        case InputAPI::GameInputGamepadA: return GamepadControl::FaceDown;
        case InputAPI::GameInputGamepadB: return GamepadControl::FaceRight;
        case InputAPI::GameInputGamepadX: return GamepadControl::FaceLeft;
        case InputAPI::GameInputGamepadY: return GamepadControl::FaceUp;
        case InputAPI::GameInputGamepadLeftShoulder: return GamepadControl::L;
        case InputAPI::GameInputGamepadRightShoulder: return GamepadControl::R;
        case InputAPI::GameInputGamepadMenu: return GamepadControl::Plus;
        case kUp | kDown: return GamepadControl::DpadVertical;
        case kLeft | kRight: return GamepadControl::DpadHorizontal;
        case kUp | kDown | kLeft | kRight: return GamepadControl::DpadAllDirections;
        default: return std::nullopt;
        }
    }

    const MenuBinding* FindMenuBinding(InputAction action)
    {
        for (const MenuBinding& binding : kMenuBindings)
        {
            if (binding.Action == action) return &binding;
        }
        return nullptr;
    }

    // 各操作の先頭の割り当てから画像を求める。一つでも画像がない装置は 0 枚にして誤った提示を出さない。
    InputHint MakeMenuHint(std::span<const InputAction> actions)
    {
        InputHint hint;
        std::uint32_t buttons = 0;
        std::array<KeyboardMouseControl, 4> keys{};
        bool hasAllKeys = actions.size() <= keys.size();
        for (std::size_t index = 0; index < actions.size() && hasAllKeys; ++index)
        {
            const MenuBinding* binding = FindMenuBinding(actions[index]);
            const std::optional<KeyboardMouseControl> key = binding ? ToKeyboardMouseControl(binding->Keys[0]) : std::nullopt;
            hasAllKeys = key.has_value();
            if (key) keys[index] = key.value();
            if (binding) buttons |= static_cast<std::uint32_t>(binding->Buttons[0]);
        }
        if (const std::optional<GamepadControl> control = (buttons != 0) ? ToGamepadControl(buttons) : std::nullopt)
        {
            hint.Gamepad[0] = control.value();
            hint.GamepadCount = 1;
        }
        if (!hasAllKeys) return hint;
        constexpr std::array<KeyboardMouseControl, 4> kArrows{KeyboardMouseControl::ArrowUp, KeyboardMouseControl::ArrowDown,
            KeyboardMouseControl::ArrowLeft, KeyboardMouseControl::ArrowRight};
        if (actions.size() == kArrows.size() && keys == kArrows)
        {
            hint.KeyboardMouse[0] = KeyboardMouseControl::ArrowKeys;
            hint.KeyboardMouseCount = 1;
        }
        else if (actions.size() <= hint.KeyboardMouse.size())
        {
            std::copy_n(keys.begin(), actions.size(), hint.KeyboardMouse.begin());
            hint.KeyboardMouseCount = actions.size();
        }
        return hint;
    }

    constexpr std::uint8_t kMoveForward = 'W';
    constexpr std::uint8_t kMoveLeft = 'A';
    constexpr std::uint8_t kMoveBackward = 'S';
    constexpr std::uint8_t kMoveRight = 'D';

    using ButtonSample = InputButtonSample;

    ButtonSample AnyOf(ButtonSample first, ButtonSample second)
    {
        return {first.IsDown || second.IsDown, first.IsPrevious || second.IsPrevious};
    }

    ButtonSample ReadKey(const InputManager& input, std::uint8_t key)
    {
        const bool isDown = input.IsKeyDown(key);
        // 復帰時の比較基準を引き継ぎ、押しっぱなしを新しい押下にしない。
        return {isDown, isDown ? !input.IsKeyPressed(key) : input.IsKeyReleased(key)};
    }

    ButtonSample ReadMouseButton(const InputManager& input, InputAPI::GameInputMouseButtons button)
    {
        const bool isDown = input.IsMouseButtonDown(button);
        return {isDown, isDown ? !input.IsMouseButtonPressed(button) : input.IsMouseButtonReleased(button)};
    }

    ButtonSample ReadModifier(
        const InputManager& input,
        std::uint8_t generic,
        std::uint8_t left,
        std::uint8_t right)
    {
        return AnyOf(ReadKey(input, generic), AnyOf(ReadKey(input, left), ReadKey(input, right)));
    }

    // ツールがキーボードを占有している間は、ゲーム操作のキーを押していない扱いにする。
    ButtonSample ReadGameKey(const InputManager& input, bool isKeyboardCaptured, std::uint8_t key)
    {
        if (isKeyboardCaptured)
        {
            return ButtonSample{};
        }
        return ReadKey(input, key);
    }

    // 割り当てのキー。Shift・Ctrl・Alt は左右どちらでもよい。
    ButtonSample ReadBindingKey(const InputManager& input, bool isKeyboardCaptured, std::uint32_t key)
    {
        if (isKeyboardCaptured || key == 0) return {};
        switch (key)
        {
        case VK_SHIFT: return ReadModifier(input, VK_SHIFT, VK_LSHIFT, VK_RSHIFT);
        case VK_CONTROL: return ReadModifier(input, VK_CONTROL, VK_LCONTROL, VK_RCONTROL);
        case VK_MENU: return ReadModifier(input, VK_MENU, VK_LMENU, VK_RMENU);
        // Alt + Tab の切替は、ウィンドウが失焦する前に Tab だけ読めてしまうので数えない。
        case VK_TAB: return ReadModifier(input, VK_MENU, VK_LMENU, VK_RMENU).IsDown ? ButtonSample{} : ReadKey(input, VK_TAB);
        default: return ReadKey(input, static_cast<std::uint8_t>(key));
        }
    }

    // ボタンにトリガーの押下（しきい値以上）を加えた値。割り当てのボタン値と同じ形。
    std::uint32_t GetPadButtons(const InputAPI::GameInputGamepadState& state)
    {
        std::uint32_t buttons = static_cast<std::uint32_t>(state.buttons) &
            ~(ControlBindings::kGamepadLeftTrigger | ControlBindings::kGamepadRightTrigger);
        if (state.leftTrigger >= kTriggerThreshold) buttons |= ControlBindings::kGamepadLeftTrigger;
        if (state.rightTrigger >= kTriggerThreshold) buttons |= ControlBindings::kGamepadRightTrigger;
        return buttons;
    }

    // 標準ゲームパッドがない場合は押していない扱いにする。
    ButtonSample ReadPadButton(const ControllerInput* pad, std::uint32_t button)
    {
        if (!pad || button == 0) return {};

        return {(GetPadButtons(pad->Gamepad) & button) != 0, (GetPadButtons(pad->PreviousGamepad) & button) != 0};
    }

    float ApplyDeadZone(float value)
    {
        if (std::abs(value) < kStickDeadZone)
        {
            return 0.0f;
        }
        return value;
    }
}

// Update の手順の間で受け渡す、1 フレーム分の値。
struct InputActions::KeyboardMouseButtons
{
    InputButtonSample LeftMouse;
    InputButtonSample RightMouse;
    InputButtonSample MiddleMouse;
};

struct InputActions::GamepadFrame
{
    // 先頭の標準ゲームパッド。なければ nullptr。
    const ControllerInput* Pad = nullptr;
};

// ===== 準備 =====

std::shared_ptr<InputActions> InputActions::GetInstance()
{
    static std::shared_ptr<InputActions> instance(new InputActions());
    return instance;
}

void InputActions::SetBindings(const ControlBindingsData& bindings)
{
    m_Bindings = bindings;
    m_GamepadBindings.clear();
    for (const bool isCombo : {true, false})
    {
        const std::uint32_t modifier = isCombo ? m_Bindings.Get(RebindableAction::ComboModifier, BindingDevice::Gamepad) : 0u;
        if (!isCombo)
        {
            for (const FixedGamepadBinding& binding : kFixedGamepadBindings)
            {
                m_GamepadBindings.push_back({binding.Action, static_cast<std::uint32_t>(binding.Button), 0u});
            }
        }
        for (const ControlBindings::ActionInfo& info : ControlBindings::GetActions())
        {
            if (isCombo && info.FixedGamepadChord[0] != 0)
            {
                m_GamepadBindings.push_back({info.Input, info.FixedGamepadChord[1], info.FixedGamepadChord[0], true});
            }
            const std::uint32_t button = m_Bindings.Get(info.Action, BindingDevice::Gamepad);
            if (button != 0 && info.IsGamepadCombo == isCombo)
            {
                m_GamepadBindings.push_back({info.Input, button, modifier});
            }
        }
    }
}

// ===== 毎フレーム =====

void InputActions::Update(const InputManager& input, float realDeltaTime, bool isKeyboardCaptured, bool isMouseCaptured)
{
    m_PreviousStates = m_States;
    m_States = {};
    m_PressedBindingInputs = {};
    m_IsTransitionResetPending = input.IsTransitionResetThisFrame();
    m_IsGamepadAvailable = false;
    m_WheelStep = 0;
    m_RightStick = Vector2::Zero;
    m_PreviousRightStick = Vector2::Zero;
    // フォーカス喪失は通常の解放と区別し、全信号を消す。
    if (!input.IsActive())
    {
        m_LeftStickSnapback = {};
        m_RightStickSnapback = {};
        m_ConsumedGamepadButtons = 0;
        m_ActiveGamepadCombos = {};
        return;
    }

    // 順序に意味がある。手順はそれぞれ別の操作を設定し、ゲームパッドの組み合わせは単独のボタンより先に解く。
    // 操作提示の装置判定は、接続・復帰のフレームで途中で戻るので最後に置く。
    const KeyboardMouseButtons keyboardMouse = ReadKeyboardMouseButtons(input, isMouseCaptured);
#if defined(_DEBUG)
    SetDebugShortcuts(input, isKeyboardCaptured, keyboardMouse);
#endif
    SetKeyboardMouseAxes(input, isKeyboardCaptured, isMouseCaptured, keyboardMouse);
    const GamepadFrame gamepad = ReadGamepad(input, realDeltaTime);
    const PadActionSamples padActions = ReadGamepadButtons(gamepad);
    SetActionButtons(input, isKeyboardCaptured, isMouseCaptured, gamepad, padActions);
    UpdatePressedBindingInputs(input, isKeyboardCaptured, isMouseCaptured, gamepad);
    UpdateLastUsedDevice(input, isKeyboardCaptured, isMouseCaptured, keyboardMouse, gamepad);
}

// ===== 終了 =====

void InputActions::Shutdown()
{
    m_States = {};
    m_InputMode = InputMode::Player;
    m_IsGamepadAvailable = false;
    m_IsGamepadLastUsed = true;
    m_WheelStep = 0;
    m_RightStick = Vector2::Zero;
    m_PreviousRightStick = Vector2::Zero;
    m_LeftStickSnapback = {};
    m_RightStickSnapback = {};
    m_ConsumedGamepadButtons = 0;
    m_ActiveGamepadCombos = {};
}

// ===== 細部 =====

// ----- 入力の問い合わせ -----

bool InputActions::IsActionAvailable(InputAction action) const
{
    if (action >= InputAction::Move && action <= InputAction::ItemSlotRight)
    {
        return m_InputMode == InputMode::Player;
    }
    if (action >= InputAction::Quit && action <= InputAction::MenuToggleHud)
    {
        return m_InputMode == InputMode::Menu;
    }
    // カメラ、ポーズ、開発用操作は利用側が制御する。
    return true;
}

std::optional<Vector2> InputActions::GetLockTargetSwitchDirection(float stickDeadZone) const
{
    if (!IsActionAvailable(InputAction::LockTargetLookPrevious)) return std::nullopt;

    Vector2 keyboardDirection{
        static_cast<float>(IsPressed(InputAction::LockTargetLookNext)) - static_cast<float>(IsPressed(InputAction::LockTargetLookPrevious)),
        static_cast<float>(IsPressed(InputAction::LockTargetLookUp)) - static_cast<float>(IsPressed(InputAction::LockTargetLookDown))};
    if (keyboardDirection.LengthSquared() > 0.0f)
    {
        keyboardDirection.Normalize();
        return keyboardDirection;
    }

    if (!std::isfinite(stickDeadZone) || stickDeadZone <= 0.0f || stickDeadZone >= 1.0f) return std::nullopt;

    const float previousLength = m_PreviousRightStick.Length();
    const float currentLength = m_RightStick.Length();
    if (previousLength < stickDeadZone && currentLength >= stickDeadZone)
    {
        return m_RightStick / currentLength;
    }
    return std::nullopt;
}

int InputActions::GetLockTargetWheelStep() const
{
    return IsActionAvailable(InputAction::LockTargetLookPrevious) ? m_WheelStep : 0;
}

bool InputActions::IsDown(InputAction action) const
{
    return IsActionAvailable(action) && m_States.at(static_cast<std::size_t>(action)).IsDown;
}

bool InputActions::IsPressed(InputAction action) const
{
    return IsActionAvailable(action) && m_States.at(static_cast<std::size_t>(action)).IsPressed;
}

bool InputActions::IsReleased(InputAction action) const
{
    return IsActionAvailable(action) && m_States.at(static_cast<std::size_t>(action)).IsReleased;
}

Vector3 InputActions::GetValue(InputAction action, bool isGamepadIncluded) const
{
    if (!IsActionAvailable(action)) return Vector3::Zero;

    const InputActions::ActionState& state = m_States.at(static_cast<std::size_t>(action));
    if (state.IsButton)
    {
        return Vector3(
            (state.Value.x != 0.0f || (isGamepadIncluded && state.GamepadValue.x != 0.0f)) ? 1.0f : 0.0f,
            0.0f,
            0.0f);
    }
    Vector3 value = state.Value + (isGamepadIncluded ? state.GamepadValue : Vector3::Zero);
    if (action == InputAction::Move && value.LengthSquared() > 1.0f)
    {
        value.Normalize();
    }
    if (action == InputAction::CameraLook)
    {
        value.x = std::clamp(value.x, -1.0f, 1.0f);
        value.y = std::clamp(value.y, -1.0f, 1.0f);
    }
    return value;
}

std::optional<InputHint> InputActions::GetInputHint(std::string_view name)
{
    for (const MenuBinding& binding : kMenuBindings)
    {
        if (name == binding.HintName) return MakeMenuHint(std::span<const InputAction>(&binding.Action, 1));
    }
    for (const CombinedHint& combined : kCombinedHints)
    {
        if (name == combined.Name) return MakeMenuHint(std::span<const InputAction>(combined.Actions.data(), combined.Count));
    }
    for (const AnalogHint& analog : kAnalogHints)
    {
        if (name == analog.Name) return analog.Hint;
    }
    return std::nullopt;
}

// ----- Update の手順（呼び出し順） -----

InputActions::KeyboardMouseButtons InputActions::ReadKeyboardMouseButtons(const InputManager& input, bool isMouseCaptured)
{
    KeyboardMouseButtons keyboardMouse;
    keyboardMouse.LeftMouse = isMouseCaptured ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseLeftButton);
    keyboardMouse.RightMouse = isMouseCaptured ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseRightButton);
    keyboardMouse.MiddleMouse = isMouseCaptured ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseMiddleButton);
    return keyboardMouse;
}

#if defined(_DEBUG)
void InputActions::SetDebugShortcuts(const InputManager& input, bool isKeyboardCaptured, const KeyboardMouseButtons& keyboardMouse)
{
    // 開発用ショートカット。F1〜F4 は表示、F5〜F7 は時間と流れ、F9 は結果を変える操作。
    // F10 は Windows のメニュー鍵、F12 はデバッガーの中断鍵なので使わない。
    SetButton(InputAction::ToggleEditorMode, ReadGameKey(input, isKeyboardCaptured, VK_F1));
    SetButton(InputAction::EditorSelect, keyboardMouse.LeftMouse);
    SetButton(InputAction::EditorScale, ReadGameKey(input, isKeyboardCaptured, '1'));
    SetButton(InputAction::EditorRotate, ReadGameKey(input, isKeyboardCaptured, '2'));
    SetButton(InputAction::EditorMove, ReadGameKey(input, isKeyboardCaptured, '3'));
    SetButton(InputAction::EditorTogglePickTarget, ReadGameKey(input, isKeyboardCaptured, '4'));
    SetButton(InputAction::EditorFast, ReadBindingKey(input, isKeyboardCaptured, VK_CONTROL));
    SetButton(InputAction::ToggleGizmos, ReadKey(input, VK_F2));
    SetButton(InputAction::TogglePerformance, ReadKey(input, VK_F3));
    SetButton(InputAction::EditorToggleSimulation, ReadGameKey(input, isKeyboardCaptured, VK_F5));
    SetButton(InputAction::EditorStepFrame, ReadGameKey(input, isKeyboardCaptured, VK_F6));
    SetButton(InputAction::NextScene, ReadGameKey(input, isKeyboardCaptured, VK_F7));
    SetButton(InputAction::DebugPlayerDeath, ReadGameKey(input, isKeyboardCaptured, VK_F9));
}
#endif

void InputActions::SetKeyboardMouseAxes(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured,
    const KeyboardMouseButtons& keyboardMouse)
{
    SetButton(InputAction::CameraLookDrag, keyboardMouse.RightMouse);

    // キーボード・マウスのプレイヤー操作。切替状態はここに持たない。
    const ButtonSample lookLeft = ReadGameKey(input, isKeyboardCaptured, 'J');
    const ButtonSample lookRight = ReadGameKey(input, isKeyboardCaptured, 'L');
    const ButtonSample lookUp = ReadGameKey(input, isKeyboardCaptured, 'I');
    const ButtonSample lookDown = ReadGameKey(input, isKeyboardCaptured, 'K');
    SetButton(InputAction::LockTargetLookPrevious, lookLeft);
    SetButton(InputAction::LockTargetLookNext, lookRight);
    SetButton(InputAction::LockTargetLookUp, lookUp);
    SetButton(InputAction::LockTargetLookDown, lookDown);

    const float horizontal = static_cast<float>(ReadGameKey(input, isKeyboardCaptured, kMoveRight).IsDown) - static_cast<float>(ReadGameKey(input, isKeyboardCaptured, kMoveLeft).IsDown);
    const float forward = static_cast<float>(ReadGameKey(input, isKeyboardCaptured, kMoveForward).IsDown) - static_cast<float>(ReadGameKey(input, isKeyboardCaptured, kMoveBackward).IsDown);
    InputActions::ActionState& move = m_States[static_cast<std::size_t>(InputAction::Move)];
    move.Value = Vector3(horizontal, 0.0f, forward);
    // 自由カメラは従来の Q/E 昇降を保つ。プレイヤーとの使い分けは利用側が決める。
    InputActions::ActionState& cameraMove = m_States[static_cast<std::size_t>(InputAction::CameraMove)];
    cameraMove.Value = Vector3(
        horizontal,
        static_cast<float>(ReadGameKey(input, isKeyboardCaptured, 'Q').IsDown) - static_cast<float>(ReadGameKey(input, isKeyboardCaptured, 'E').IsDown),
        forward);
    InputActions::ActionState& look = m_States[static_cast<std::size_t>(InputAction::CameraLook)];
    look.Value = Vector3(
        static_cast<float>(lookRight.IsDown) - static_cast<float>(lookLeft.IsDown),
        static_cast<float>(lookUp.IsDown) - static_cast<float>(lookDown.IsDown),
        0.0f);
    m_States[static_cast<std::size_t>(InputAction::PodAim)].Value = look.Value;
    const MouseInput& mouse = input.GetMouse();
    // 一目盛りの値は装置で違うので、量は見ずに回した向きだけを使う。
    if (!isMouseCaptured && mouse.WheelY != 0) m_WheelStep = (mouse.WheelY < 0) ? 1 : -1;
    const Vector3 mouseDelta = isMouseCaptured ? Vector3::Zero :
        Vector3(static_cast<float>(mouse.DeltaX), -static_cast<float>(mouse.DeltaY), 0.0f);
    m_States[static_cast<std::size_t>(InputAction::MouseLookDelta)].Value = mouseDelta;
    if (keyboardMouse.RightMouse.IsDown)
    {
        m_States[static_cast<std::size_t>(InputAction::CameraLookDelta)].Value = mouseDelta;
    }
}

InputActions::GamepadFrame InputActions::ReadGamepad(const InputManager& input, float realDeltaTime)
{
    InputActions::ActionState& move = m_States[static_cast<std::size_t>(InputAction::Move)];
    InputActions::ActionState& cameraMove = m_States[static_cast<std::size_t>(InputAction::CameraMove)];
    InputActions::ActionState& look = m_States[static_cast<std::size_t>(InputAction::CameraLook)];
    const ControllerInput* menuPad = nullptr;
    // 複数装置を合算せず、従来と同じ先頭の標準ゲームパッドを使う。
    for (const InputManager::Controller& controller : input.GetControllers())
    {
        const ControllerInput& state = controller.GetInput();
        if ((state.Kind & InputAPI::GameInputKindGamepad) == 0)
        {
            continue;
        }
        menuPad = &state;
        m_IsGamepadAvailable = true;
        const GameInput::v4::GameInputGamepadState& gamepad = state.Gamepad;
        // 走行中に放したときの戻りで逆向きに入り、折返し走行になるのを防ぐ。
        const Vector2 leftStick = FilterStickSnapback(m_LeftStickSnapback,
            Vector2(ApplyDeadZone(gamepad.leftThumbstickX), ApplyDeadZone(gamepad.leftThumbstickY)),
            realDeltaTime);
        move.GamepadValue = Vector3(leftStick.x, 0.0f, leftStick.y);
        cameraMove.GamepadValue = Vector3(
            move.GamepadValue.x,
            gamepad.rightTrigger - gamepad.leftTrigger,
            move.GamepadValue.z);
        const Vector2 rightStick = FilterStickSnapback(m_RightStickSnapback,
            Vector2(ApplyDeadZone(gamepad.rightThumbstickX), ApplyDeadZone(gamepad.rightThumbstickY)),
            realDeltaTime);
        look.GamepadValue = Vector3(rightStick.x, rightStick.y, 0.0f);
        m_States[static_cast<std::size_t>(InputAction::PodAim)].GamepadValue = look.GamepadValue;
        // 対象切替は軸ごとのデッドゾーンを通す前の長さで判定する。
        m_RightStick = {gamepad.rightThumbstickX, gamepad.rightThumbstickY};
        // 復帰・再接続時も InputManager と同じ比較基準を使う。
        m_PreviousRightStick = {state.PreviousGamepad.rightThumbstickX, state.PreviousGamepad.rightThumbstickY};
        break;
    }
    if (!m_IsGamepadAvailable)
    {
        m_LeftStickSnapback = {};
        m_RightStickSnapback = {};
    }
    return {menuPad};
}

InputActions::PadActionSamples InputActions::ReadGamepadButtons(const GamepadFrame& gamepad)
{
    const ControllerInput* menuPad = gamepad.Pad;
    PadActionSamples padActions{};
    const std::uint32_t buttons = menuPad ? GetPadButtons(menuPad->Gamepad) : 0;
    // 組み合わせで使ったボタンは、主ボタンを離すまで通常操作に使わない。
    m_ConsumedGamepadButtons &= buttons;
    for (const GamepadBinding& binding : m_GamepadBindings)
    {
        if (binding.Modifier == 0)
        {
            continue;
        }

        const ButtonSample button = ReadPadButton(menuPad, binding.Button);
        const ButtonSample modifier = ReadPadButton(menuPad, binding.Modifier);
        const std::size_t index = static_cast<std::size_t>(binding.Action);
        const bool isComboPreviouslyActive = m_ActiveGamepadCombos[index];
        // 修飾キーを押したまま主ボタンを押した時に開始する。順を問わない組み合わせは、後から押した方で開始する。
        const bool isNewlyPressed = !button.IsPrevious || (binding.IsAnyOrder && !modifier.IsPrevious);
        const bool isComboActive = modifier.IsDown && button.IsDown && (isComboPreviouslyActive || isNewlyPressed);
        m_ActiveGamepadCombos[index] = isComboActive;
        padActions[index] = {isComboActive, isComboPreviouslyActive};
        if (isComboActive)
        {
            m_ConsumedGamepadButtons |= binding.IsAnyOrder ? (binding.Button | binding.Modifier) : binding.Button;
        }
    }
    for (const GamepadBinding& binding : m_GamepadBindings)
    {
        if (binding.Modifier != 0)
        {
            continue;
        }

        if ((m_ConsumedGamepadButtons & binding.Button) == 0)
        {
            padActions[static_cast<std::size_t>(binding.Action)] = ReadPadButton(menuPad, binding.Button);
        }
    }
    return padActions;
}

void InputActions::SetActionButtons(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured,
    const GamepadFrame& gamepad, const PadActionSamples& padActions)
{
    const ControllerInput* menuPad = gamepad.Pad;
    const auto padAction = [&padActions](InputAction action) { return padActions[static_cast<std::size_t>(action)]; };
    // プレイヤーが変えられる操作。キーとマウスは同じ操作の押下としてまとめる。
    for (const ControlBindings::ActionInfo& info : ControlBindings::GetActions())
    {
        ButtonSample keyboard = ReadBindingKey(input, isKeyboardCaptured, m_Bindings.Get(info.Action, BindingDevice::Keyboard));
        const std::uint32_t mouseButton = m_Bindings.Get(info.Action, BindingDevice::Mouse);
        if (!isMouseCaptured && mouseButton != 0)
        {
            keyboard = AnyOf(keyboard, ReadMouseButton(input, static_cast<InputAPI::GameInputMouseButtons>(mouseButton)));
        }
        SetButton(info.Input, keyboard, padAction(info.Input));
    }
    // 道具とライトは入力だけを予約し、UI や動作はまだ実装しない。
    for (const FixedKeyBinding& binding : kFixedKeyBindings)
    {
        SetButton(binding.Action, ReadGameKey(input, isKeyboardCaptured, binding.Key), padAction(binding.Action));
    }
    for (const MenuBinding& binding : kMenuBindings)
    {
        ButtonSample keyboard;
        ButtonSample pad;
        for (const std::uint8_t key : binding.Keys)
        {
            if (key != 0) keyboard = AnyOf(keyboard, ReadGameKey(input, isKeyboardCaptured, key));
        }
        for (const InputAPI::GameInputGamepadButtons button : binding.Buttons)
        {
            if (button != kNoGamepadButton) pad = AnyOf(pad, ReadPadButton(menuPad, button));
        }
        SetButton(binding.Action, keyboard, pad);
    }
}

// 割り当ての変更で待っている入力。同じ装置で同時に押したときは表の先頭を採る。
void InputActions::UpdatePressedBindingInputs(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured, const GamepadFrame& gamepad)
{
    const auto isPressed = [](ButtonSample sample) { return sample.IsDown && !sample.IsPrevious; };
    for (int index = 0; index < static_cast<int>(BindingDevice::Count); ++index)
    {
        const BindingDevice device = static_cast<BindingDevice>(index);
        for (const ControlBindings::InputName& candidate : ControlBindings::GetInputs(device))
        {
            ButtonSample sample;
            switch (device)
            {
            case BindingDevice::Keyboard: sample = ReadBindingKey(input, isKeyboardCaptured, candidate.Value); break;
            case BindingDevice::Mouse:
                sample = isMouseCaptured ? ButtonSample{} : ReadMouseButton(input, static_cast<InputAPI::GameInputMouseButtons>(candidate.Value));
                break;
            default: sample = ReadPadButton(gamepad.Pad, candidate.Value); break;
            }
            if (isPressed(sample))
            {
                m_PressedBindingInputs[static_cast<std::size_t>(index)] = candidate.Value;
                break;
            }
        }
    }
}

void InputActions::UpdateLastUsedDevice(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured,
    const KeyboardMouseButtons& keyboardMouse, const GamepadFrame& gamepad)
{
    // 操作提示の装置。接続・復帰のフレームは押下の比較基準が揃わないので判定しない。
    if (m_IsTransitionResetPending) return;
    const MouseInput& mouse = input.GetMouse();
    const ControllerInput* menuPad = gamepad.Pad;
    bool isKeyboardMouseUsed = false;
    if (!isKeyboardCaptured)
    {
        for (int key = 1; key < 256 && !isKeyboardMouseUsed; ++key)
        {
            isKeyboardMouseUsed = input.IsKeyPressed(static_cast<std::uint8_t>(key));
        }
    }
    if (!isMouseCaptured)
    {
        const auto isPressed = [](ButtonSample sample) { return sample.IsDown && !sample.IsPrevious; };
        isKeyboardMouseUsed = isKeyboardMouseUsed || isPressed(keyboardMouse.LeftMouse) || isPressed(keyboardMouse.RightMouse) || isPressed(keyboardMouse.MiddleMouse) ||
            mouse.DeltaX != 0 || mouse.DeltaY != 0 || mouse.WheelX != 0 || mouse.WheelY != 0;
    }
    bool isGamepadUsed = false;
    if (menuPad)
    {
        // 軸は閾値を越えた瞬間だけ数え、スティックのドリフトで固定されないようにする。
        const auto isTilted = [](const GameInput::v4::GameInputGamepadState& state)
        {
            return ApplyDeadZone(state.leftThumbstickX) != 0.0f || ApplyDeadZone(state.leftThumbstickY) != 0.0f ||
                ApplyDeadZone(state.rightThumbstickX) != 0.0f || ApplyDeadZone(state.rightThumbstickY) != 0.0f ||
                state.leftTrigger >= kTriggerThreshold || state.rightTrigger >= kTriggerThreshold;
        };
        isGamepadUsed = (static_cast<std::uint32_t>(menuPad->Gamepad.buttons) & ~static_cast<std::uint32_t>(menuPad->PreviousGamepad.buttons)) != 0 ||
            (isTilted(menuPad->Gamepad) && !isTilted(menuPad->PreviousGamepad));
    }
    if (isGamepadUsed)
    {
        m_IsGamepadLastUsed = true;
    }
    else if (isKeyboardMouseUsed)
    {
        m_IsGamepadLastUsed = false;
    }
}

void InputActions::SetButton(InputAction action, ButtonSample keyboardMouse, ButtonSample gamepad)
{
    ActionState& state = m_States[static_cast<std::size_t>(action)];
    const ButtonSample combined = AnyOf(keyboardMouse, gamepad);
    state.IsButton = true;
    state.IsDown = combined.IsDown;
    // 装置の切断で生の前回値がなくなっても、操作の解放を通知する。
    const bool isPrevious = combined.IsPrevious ||
        (!m_IsTransitionResetPending && m_PreviousStates[static_cast<std::size_t>(action)].IsDown);
    state.IsPressed = combined.IsDown && !isPrevious;
    state.IsReleased = !combined.IsDown && isPrevious;
    state.Value.x = keyboardMouse.IsDown ? 1.0f : 0.0f;
    state.GamepadValue.x = gamepad.IsDown ? 1.0f : 0.0f;
}

Vector2 InputActions::FilterStickSnapback(StickSnapback& snapback, const Vector2& stick, float realDeltaTime)
{
    const float tilt = stick.Length();
    if (snapback.Seconds > 0.0f)
    {
        snapback.Seconds -= realDeltaTime;
        // 逆向きの大きな入力は新しい「大きく倒した方向」として扱わず、先に捨てる。
        if (tilt > 0.0f && stick.Dot(snapback.Direction) < kSnapbackOppositeDot * tilt)
        {
            return Vector2::Zero;
        }
    }
    if (tilt > kSnapbackHighTilt)
    {
        snapback.Direction = stick / tilt;
        snapback.Seconds = kSnapbackSeconds;
    }
    return stick;
}
