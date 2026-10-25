#include "InputActions.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "InputManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kStickDeadZone = 0.15f;
    constexpr float kTriggerThreshold = 0.5f;

    // 操作の読取とヒントが同じ割り当てを見る。ゲームパッドは実装済みの操作だけ。
    struct GameplayBinding
    {
        InputAction Action;
        std::uint8_t Key;
        InputAPI::GameInputMouseButtons Mouse;
        bool RightTrigger;
    };
    constexpr auto kNoMouse = static_cast<InputAPI::GameInputMouseButtons>(0);
    constexpr GameplayBinding kGameplayBindings[] =
    {
        {InputAction::Jump, VK_SPACE, kNoMouse, false},
        {InputAction::LightAttack, 'H', InputAPI::GameInputMouseLeftButton, false},
        {InputAction::HeavyAttack, 'U', InputAPI::GameInputMouseRightButton, false},
        {InputAction::Dash, VK_SHIFT, kNoMouse, true}
    };
    constexpr std::uint8_t kMoveForward = 'W';
    constexpr std::uint8_t kMoveLeft = 'A';
    constexpr std::uint8_t kMoveBackward = 'S';
    constexpr std::uint8_t kMoveRight = 'D';

    using ButtonSample = InputButtonSample;

    ButtonSample AnyOf(ButtonSample first, ButtonSample second)
    {
        return {first.Down || second.Down, first.Previous || second.Previous};
    }

    ButtonSample AllOf(ButtonSample first, ButtonSample second)
    {
        return {first.Down && second.Down, first.Previous && second.Previous};
    }

    ButtonSample ReadKey(const InputManager& input, std::uint8_t key)
    {
        const bool down = input.IsKeyDown(key);
        // 復帰時の比較基準を引き継ぎ、押しっぱなしを新しい押下にしない。
        return {down, down ? !input.IsKeyPressed(key) : input.IsKeyReleased(key)};
    }

    ButtonSample ReadMouseButton(const InputManager& input, InputAPI::GameInputMouseButtons button)
    {
        const bool down = input.IsMouseButtonDown(button);
        return {down, down ? !input.IsMouseButtonPressed(button) : input.IsMouseButtonReleased(button)};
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
    ButtonSample ReadGameKey(const InputManager& input, bool captureKeyboard, std::uint8_t key)
    {
        return captureKeyboard ? ButtonSample{} : ReadKey(input, key);
    }

    // 標準ゲームパッドがない場合は押していない扱いにする。
    ButtonSample ReadPadButton(const ControllerInput* pad, InputAPI::GameInputGamepadButtons button)
    {
        if (!pad) return {};
        return {(pad->Gamepad.buttons & button) != 0, (pad->PreviousGamepad.buttons & button) != 0};
    }

    float ApplyDeadZone(float value)
    {
        return (std::abs(value) < kStickDeadZone) ? 0.0f : value;
    }
}

std::shared_ptr<InputActions> InputActions::GetInstance()
{
    static std::shared_ptr<InputActions> instance(new InputActions());
    return instance;
}

void InputActions::SetButton(InputAction action, ButtonSample keyboardMouse, ButtonSample gamepad)
{
    ActionState& state = m_States[static_cast<std::size_t>(action)];
    const ButtonSample combined = AnyOf(keyboardMouse, gamepad);
    state.IsButton = true;
    state.Down = combined.Down;
    // 装置の切断で生の前回値がなくなっても、操作の解放を通知する。
    const bool previous = combined.Previous ||
        (!m_ResetTransitions && m_PreviousStates[static_cast<std::size_t>(action)].Down);
    state.Pressed = combined.Down && !previous;
    state.Released = !combined.Down && previous;
    state.Value.x = keyboardMouse.Down ? 1.0f : 0.0f;
    state.GamepadValue.x = gamepad.Down ? 1.0f : 0.0f;
}

void InputActions::Update(const InputManager& input, bool captureKeyboard, bool captureMouse)
{
    m_PreviousStates = m_States;
    m_States = {};
    m_ResetTransitions = input.DidResetTransitions();
    m_KeyboardAvailable = input.IsActive() && !captureKeyboard;
    m_MouseAvailable = input.IsActive() && !captureMouse;
    m_GamepadAvailable = false;
    m_PreviousRightStickX = 0.0f;
    // フォーカス喪失は通常の解放と区別し、全信号を消す。
    if (!input.IsActive())
        return;
    const ButtonSample shift = captureKeyboard ? ButtonSample{} : ReadModifier(input, VK_SHIFT, VK_LSHIFT, VK_RSHIFT);
    const ButtonSample control = captureKeyboard ? ButtonSample{} : ReadModifier(input, VK_CONTROL, VK_LCONTROL, VK_RCONTROL);
    const ButtonSample alt = captureKeyboard ? ButtonSample{} : ReadModifier(input, VK_MENU, VK_LMENU, VK_RMENU);
    const ButtonSample leftMouse = captureMouse ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseLeftButton);
    const ButtonSample rightMouse = captureMouse ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseRightButton);
    const ButtonSample middleMouse = captureMouse ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseMiddleButton);

#if defined(_DEBUG)
    // 開発用の既存ショートカット。
    SetButton(InputAction::ToggleCameraMode, ReadGameKey(input, captureKeyboard, VK_F1));
    SetButton(InputAction::TogglePerformance, ReadKey(input, VK_F3));
    SetButton(InputAction::ToggleGizmos, ReadKey(input, VK_F2));
    SetButton(InputAction::NextScene, ReadGameKey(input, captureKeyboard, '0'));
#endif

    // キーボード・マウスのプレイヤー操作。切替状態はここに持たない。
    SetButton(InputAction::Walk, control);
    SetButton(InputAction::PodFireToggle, ReadGameKey(input, captureKeyboard, VK_TAB));
    SetButton(InputAction::PodRelease, AnyOf(leftMouse, rightMouse));
    SetButton(InputAction::Interact, ReadGameKey(input, captureKeyboard, 'E'));
    SetButton(InputAction::LockOn, ReadGameKey(input, captureKeyboard, 'Q'));
    SetButton(InputAction::LockTargetLookPrevious, ReadGameKey(input, captureKeyboard, 'J'));
    SetButton(InputAction::LockTargetLookNext, ReadGameKey(input, captureKeyboard, 'L'));
    SetButton(InputAction::LockTargetPrevious, AllOf(ReadGameKey(input, captureKeyboard, 'Q'), ReadGameKey(input, captureKeyboard, VK_LEFT)));
    SetButton(InputAction::LockTargetNext, AllOf(ReadGameKey(input, captureKeyboard, 'Q'), ReadGameKey(input, captureKeyboard, VK_RIGHT)));
    SetButton(InputAction::PodProgram, ReadGameKey(input, captureKeyboard, '1'));
    SetButton(InputAction::CameraReset, AnyOf(ReadGameKey(input, captureKeyboard, 'C'), middleMouse));
    SetButton(InputAction::SelfDestruct, ReadGameKey(input, captureKeyboard, 'B'));
    // 道具とライトは入力だけを予約し、UI や動作はまだ実装しない。
    const ButtonSample wheelDown{!captureMouse && input.GetMouse().WheelY < 0, false};
    SetButton(InputAction::UseItem, AnyOf(AllOf(alt, ReadGameKey(input, captureKeyboard, VK_DOWN)), wheelDown));
    // ホイール差分は長押しではなく、各フレームの独立した入力イベント。
    if (wheelDown.Down)
        m_States[static_cast<std::size_t>(InputAction::UseItem)].Pressed = true;
    SetButton(InputAction::ToggleLight, ReadGameKey(input, captureKeyboard, '2'));

    const float horizontal = static_cast<float>(ReadGameKey(input, captureKeyboard, kMoveRight).Down) - static_cast<float>(ReadGameKey(input, captureKeyboard, kMoveLeft).Down);
    const float forward = static_cast<float>(ReadGameKey(input, captureKeyboard, kMoveForward).Down) - static_cast<float>(ReadGameKey(input, captureKeyboard, kMoveBackward).Down);
    InputActions::ActionState& move = m_States[static_cast<std::size_t>(InputAction::Move)];
    move.Value = Vector3(horizontal, 0.0f, forward);
    // 自由相機は従来の Q/E 昇降を保つ。プレイヤーとの使い分けは利用側が決める。
    InputActions::ActionState& cameraMove = m_States[static_cast<std::size_t>(InputAction::CameraMove)];
    cameraMove.Value = Vector3(
        horizontal,
        static_cast<float>(ReadGameKey(input, captureKeyboard, 'Q').Down) - static_cast<float>(ReadGameKey(input, captureKeyboard, 'E').Down),
        forward);
    InputActions::ActionState& look = m_States[static_cast<std::size_t>(InputAction::CameraLook)];
    look.Value = Vector3(
        static_cast<float>(ReadGameKey(input, captureKeyboard, 'L').Down) - static_cast<float>(ReadGameKey(input, captureKeyboard, 'J').Down),
        static_cast<float>(ReadGameKey(input, captureKeyboard, 'I').Down) - static_cast<float>(ReadGameKey(input, captureKeyboard, 'K').Down),
        0.0f);
    const MouseInput& mouse = input.GetMouse();
    const Vector3 mouseDelta = captureMouse ? Vector3::Zero :
        Vector3(static_cast<float>(mouse.DeltaX), -static_cast<float>(mouse.DeltaY), 0.0f);
    m_States[static_cast<std::size_t>(InputAction::MouseLookDelta)].Value = mouseDelta;
    if (control.Down && leftMouse.Down && !alt.Down)
        m_States[static_cast<std::size_t>(InputAction::CameraLookDelta)].Value = mouseDelta;

    ButtonSample trigger;
    const ControllerInput* menuPad = nullptr;
    // 複数装置を合算せず、従来と同じ先頭の標準ゲームパッドを使う。
    for (const InputManager::Controller& controller : input.GetControllers())
    {
        const ControllerInput& state = controller.GetInput();
        if ((state.Kind & InputAPI::GameInputKindGamepad) == 0)
            continue;
        menuPad = &state;
        m_GamepadAvailable = true;
        const GameInput::v3::GameInputGamepadState& gamepad = state.Gamepad;
        move.GamepadValue = Vector3(
            ApplyDeadZone(gamepad.leftThumbstickX),
            0.0f,
            ApplyDeadZone(gamepad.leftThumbstickY));
        cameraMove.GamepadValue = Vector3(
            move.GamepadValue.x,
            gamepad.rightTrigger - gamepad.leftTrigger,
            move.GamepadValue.z);
        look.GamepadValue = Vector3(
            ApplyDeadZone(gamepad.rightThumbstickX),
            ApplyDeadZone(gamepad.rightThumbstickY),
            0.0f);
        m_States[static_cast<std::size_t>(InputAction::PodAim)].GamepadValue = look.GamepadValue;
        // 復帰・再接続時も InputManager と同じ比較基準を使う。
        m_PreviousRightStickX = ApplyDeadZone(state.PreviousGamepad.rightThumbstickX);
        trigger = {gamepad.rightTrigger >= kTriggerThreshold,
            state.PreviousGamepad.rightTrigger >= kTriggerThreshold};
        break;
    }
    // Shift と RT は同じ Down/Pressed/Released を公開し、行動側で閃避と継続走行を処理する。
    for (const GameplayBinding& binding : kGameplayBindings)
    {
        const ButtonSample keyboard = (binding.Key == VK_SHIFT) ? shift : ReadGameKey(input, captureKeyboard, binding.Key);
        const ButtonSample mouseButton = (!captureMouse && binding.Mouse != kNoMouse) ? ReadMouseButton(input, binding.Mouse) : ButtonSample{};
        SetButton(binding.Action, AnyOf(keyboard, mouseButton), binding.RightTrigger ? trigger : ButtonSample{});
    }
    SetButton(InputAction::Pause, AnyOf(ReadGameKey(input, captureKeyboard, 'P'), ReadGameKey(input, captureKeyboard, VK_ESCAPE)), ReadPadButton(menuPad, InputAPI::GameInputGamepadMenu));
    SetButton(InputAction::StartGame, ReadGameKey(input, captureKeyboard, 'P'), ReadPadButton(menuPad, InputAPI::GameInputGamepadMenu));
    SetButton(InputAction::Quit, ReadGameKey(input, captureKeyboard, VK_ESCAPE));
    SetButton(InputAction::MenuUp, AnyOf(ReadGameKey(input, captureKeyboard, VK_UP), ReadGameKey(input, captureKeyboard, 'W')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadUp));
    SetButton(InputAction::MenuDown, AnyOf(ReadGameKey(input, captureKeyboard, VK_DOWN), ReadGameKey(input, captureKeyboard, 'S')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadDown));
    SetButton(InputAction::MenuLeft, AnyOf(ReadGameKey(input, captureKeyboard, VK_LEFT), ReadGameKey(input, captureKeyboard, 'A')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadLeft));
    SetButton(InputAction::MenuRight, AnyOf(ReadGameKey(input, captureKeyboard, VK_RIGHT), ReadGameKey(input, captureKeyboard, 'D')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadRight));
    SetButton(InputAction::MenuConfirm, ReadGameKey(input, captureKeyboard, VK_RETURN), ReadPadButton(menuPad, InputAPI::GameInputGamepadA));
    SetButton(InputAction::MenuBack, {}, ReadPadButton(menuPad, InputAPI::GameInputGamepadB));
    SetButton(InputAction::MenuPreviousPage, ReadGameKey(input, captureKeyboard, 'Q'), ReadPadButton(menuPad, InputAPI::GameInputGamepadLeftShoulder));
    SetButton(InputAction::MenuNextPage, ReadGameKey(input, captureKeyboard, 'E'), ReadPadButton(menuPad, InputAPI::GameInputGamepadRightShoulder));
    SetButton(InputAction::MenuResetItem, ReadGameKey(input, captureKeyboard, 'R'), ReadPadButton(menuPad, InputAPI::GameInputGamepadY));
    SetButton(InputAction::MenuResetPage, ReadGameKey(input, captureKeyboard, 'T'), ReadPadButton(menuPad, InputAPI::GameInputGamepadX));
    SetButton(InputAction::MenuToggleHud, ReadGameKey(input, captureKeyboard, 'H'), ReadPadButton(menuPad, InputAPI::GameInputGamepadY));
}

int InputActions::GetLockTargetSwitchDirection(float stickDeadZone) const
{
    if (IsPressed(InputAction::LockTargetLookPrevious)) return -1;
    if (IsPressed(InputAction::LockTargetLookNext)) return 1;
    if (!std::isfinite(stickDeadZone) || stickDeadZone <= 0.0f || stickDeadZone >= 1.0f) return 0;
    const float current = GetValue(InputAction::PodAim).x;
    if (current <= -stickDeadZone && m_PreviousRightStickX > -stickDeadZone) return -1;
    if (current >= stickDeadZone && m_PreviousRightStickX < stickDeadZone) return 1;
    return 0;
}

bool InputActions::IsDown(InputAction action) const
{
    return m_States.at(static_cast<std::size_t>(action)).Down;
}

bool InputActions::IsPressed(InputAction action) const
{
    return m_States.at(static_cast<std::size_t>(action)).Pressed;
}

bool InputActions::IsReleased(InputAction action) const
{
    return m_States.at(static_cast<std::size_t>(action)).Released;
}

Vector3 InputActions::GetValue(InputAction action, bool includeGamepad) const
{
    const InputActions::ActionState& state = m_States.at(static_cast<std::size_t>(action));
    if (state.IsButton)
        return Vector3(
            (state.Value.x != 0.0f || (includeGamepad && state.GamepadValue.x != 0.0f)) ? 1.0f : 0.0f,
            0.0f,
            0.0f);
    Vector3 value = state.Value + (includeGamepad ? state.GamepadValue : Vector3::Zero);
    if (action == InputAction::Move && value.LengthSquared() > 1.0f)
        value.Normalize();
    if (action == InputAction::CameraLook)
    {
        value.x = std::clamp(value.x, -1.0f, 1.0f);
        value.y = std::clamp(value.y, -1.0f, 1.0f);
    }
    return value;
}

void InputActions::GetBindingSources(InputAction action, std::vector<InputBindingSource>& outSources) const
{
    outSources.clear();
    if (action == InputAction::Move)
    {
        if (m_KeyboardAvailable)
        {
            outSources.push_back({InputSource::Keys, {static_cast<wchar_t>(kMoveForward), static_cast<wchar_t>(kMoveLeft),
                static_cast<wchar_t>(kMoveBackward), static_cast<wchar_t>(kMoveRight)}});
        }
        if (m_GamepadAvailable) outSources.push_back({InputSource::LeftStick, {}});
        return;
    }
    for (const GameplayBinding& binding : kGameplayBindings)
    {
        if (binding.Action != action) continue;
        if (m_KeyboardAvailable)
        {
            if (binding.Key == VK_SPACE) outSources.push_back({InputSource::Space, {}});
            else if (binding.Key == VK_SHIFT) outSources.push_back({InputSource::Shift, {}});
            else outSources.push_back({InputSource::Keys, std::wstring(1, static_cast<wchar_t>(binding.Key))});
        }
        if (m_MouseAvailable)
        {
            if (binding.Mouse == InputAPI::GameInputMouseLeftButton) outSources.push_back({InputSource::MouseLeft, {}});
            else if (binding.Mouse == InputAPI::GameInputMouseRightButton) outSources.push_back({InputSource::MouseRight, {}});
        }
        if (m_GamepadAvailable && binding.RightTrigger) outSources.push_back({InputSource::RightTrigger, {}});
        break;
    }
}

void InputActions::Shutdown()
{
    m_States = {};
    m_KeyboardAvailable = m_MouseAvailable = m_GamepadAvailable = false;
    m_PreviousRightStickX = 0.0f;
}
