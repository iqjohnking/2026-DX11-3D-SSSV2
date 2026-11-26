#include "Input/InputActions.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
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

    // 操作の読取とヒントが同じ割り当てを見る。ゲームパッドは実装済みの操作だけ。
    struct GameplayBinding
    {
        InputAction Action;
        std::uint8_t Key;
        InputAPI::GameInputMouseButtons Mouse;
        bool IsRightTriggerPressed;
    };
    constexpr InputAPI::GameInputMouseButtons kNoMouse = static_cast<InputAPI::GameInputMouseButtons>(0);
    constexpr GameplayBinding kGameplayBindings[] =
    {
        {InputAction::Jump, VK_SPACE, kNoMouse, false},
        {InputAction::LightAttack, 'H', InputAPI::GameInputMouseLeftButton, false},
        {InputAction::HeavyAttack, 'U', InputAPI::GameInputMouseRightButton, false},
        {InputAction::Dash, VK_SHIFT, kNoMouse, true}
    };
    // Modifier が 0 の行は通常操作。組み合わせの優先判定もこの表を使う。
    struct GamepadBinding
    {
        InputAction Action;
        InputAPI::GameInputGamepadButtons Button;
        InputAPI::GameInputGamepadButtons Modifier;
    };
    constexpr InputAPI::GameInputGamepadButtons kNoGamepadButton = static_cast<InputAPI::GameInputGamepadButtons>(0);
    constexpr GamepadBinding kGamepadBindings[] =
    {
        {InputAction::Jump, InputAPI::GameInputGamepadA, kNoGamepadButton},
        {InputAction::LightAttack, InputAPI::GameInputGamepadX, kNoGamepadButton},
        {InputAction::HeavyAttack, InputAPI::GameInputGamepadY, kNoGamepadButton},
        {InputAction::PodFireToggle, InputAPI::GameInputGamepadLeftShoulder, kNoGamepadButton},
        {InputAction::Interact, InputAPI::GameInputGamepadB, kNoGamepadButton},
        {InputAction::CameraReset, InputAPI::GameInputGamepadRightThumbstick, kNoGamepadButton},
        {InputAction::UseItem, InputAPI::GameInputGamepadDPadUp, kNoGamepadButton},
        {InputAction::ToggleLight, InputAPI::GameInputGamepadDPadDown, kNoGamepadButton},
        {InputAction::ItemSlotLeft, InputAPI::GameInputGamepadDPadLeft, kNoGamepadButton},
        {InputAction::ItemSlotRight, InputAPI::GameInputGamepadDPadRight, kNoGamepadButton},
        {InputAction::Special1, InputAPI::GameInputGamepadX, InputAPI::GameInputGamepadRightShoulder},
        {InputAction::PodProgram, InputAPI::GameInputGamepadY, InputAPI::GameInputGamepadRightShoulder},
        {InputAction::SelfDestruct, InputAPI::GameInputGamepadRightThumbstick, InputAPI::GameInputGamepadRightShoulder}
    };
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

    // 標準ゲームパッドがない場合は押していない扱いにする。
    ButtonSample ReadPadButton(const ControllerInput* pad, InputAPI::GameInputGamepadButtons button)
    {
        if (!pad) return {};

        return {(pad->Gamepad.buttons & button) != 0, (pad->PreviousGamepad.buttons & button) != 0};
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

void InputActions::Update(const InputManager& input, float realDeltaTime, bool isKeyboardCaptured, bool isMouseCaptured)
{
    m_PreviousStates = m_States;
    m_States = {};
    m_IsTransitionResetPending = input.IsTransitionResetThisFrame();
    m_IsKeyboardAvailable = input.IsActive() && !isKeyboardCaptured;
    m_IsMouseAvailable = input.IsActive() && !isMouseCaptured;
    m_IsGamepadAvailable = false;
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
    const ButtonSample shift = isKeyboardCaptured ? ButtonSample{} : ReadModifier(input, VK_SHIFT, VK_LSHIFT, VK_RSHIFT);
    const ButtonSample control = isKeyboardCaptured ? ButtonSample{} : ReadModifier(input, VK_CONTROL, VK_LCONTROL, VK_RCONTROL);
    const ButtonSample leftMouse = isMouseCaptured ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseLeftButton);
    const ButtonSample rightMouse = isMouseCaptured ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseRightButton);
    const ButtonSample middleMouse = isMouseCaptured ? ButtonSample{} : ReadMouseButton(input, InputAPI::GameInputMouseMiddleButton);

#if defined(_DEBUG)
    // 開発用ショートカット。F1〜F4 は表示、F5〜F7 は時間と流れ、F9 は結果を変える操作。
    // F10 は Windows のメニュー鍵、F12 はデバッガーの中断鍵なので使わない。
    SetButton(InputAction::ToggleEditorMode, ReadGameKey(input, isKeyboardCaptured, VK_F1));
    SetButton(InputAction::EditorSelect, leftMouse);
    SetButton(InputAction::ToggleGizmos, ReadKey(input, VK_F2));
    SetButton(InputAction::TogglePerformance, ReadKey(input, VK_F3));
    SetButton(InputAction::EditorToggleSimulation, ReadGameKey(input, isKeyboardCaptured, VK_F5));
    SetButton(InputAction::EditorStepFrame, ReadGameKey(input, isKeyboardCaptured, VK_F6));
    SetButton(InputAction::NextScene, ReadGameKey(input, isKeyboardCaptured, VK_F7));
    SetButton(InputAction::DebugPlayerDeath, ReadGameKey(input, isKeyboardCaptured, VK_F9));
#endif

    SetButton(InputAction::CameraLookDrag, rightMouse);

    // キーボード・マウスのプレイヤー操作。切替状態はここに持たない。
    SetButton(InputAction::Walk, control);
    SetButton(InputAction::PodRelease, AnyOf(leftMouse, rightMouse));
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
    const Vector3 mouseDelta = isMouseCaptured ? Vector3::Zero :
        Vector3(static_cast<float>(mouse.DeltaX), -static_cast<float>(mouse.DeltaY), 0.0f);
    m_States[static_cast<std::size_t>(InputAction::MouseLookDelta)].Value = mouseDelta;
    if (rightMouse.IsDown)
    {
        m_States[static_cast<std::size_t>(InputAction::CameraLookDelta)].Value = mouseDelta;
    }

    ButtonSample trigger;
    ButtonSample lockTrigger;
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
        lockTrigger = {gamepad.leftTrigger >= kTriggerThreshold,
            state.PreviousGamepad.leftTrigger >= kTriggerThreshold};
        trigger = {gamepad.rightTrigger >= kTriggerThreshold,
            state.PreviousGamepad.rightTrigger >= kTriggerThreshold};
        break;
    }
    if (!m_IsGamepadAvailable)
    {
        m_LeftStickSnapback = {};
        m_RightStickSnapback = {};
    }
    std::array<ButtonSample, static_cast<std::size_t>(InputAction::Count)> padActions{};
    const std::uint32_t buttons = menuPad ? static_cast<std::uint32_t>(menuPad->Gamepad.buttons) : 0;
    // 組み合わせで使ったボタンは、主ボタンを離すまで通常操作に使わない。
    m_ConsumedGamepadButtons &= buttons;
    for (const GamepadBinding& binding : kGamepadBindings)
    {
        if (binding.Modifier == kNoGamepadButton)
        {
            continue;
        }

        const ButtonSample button = ReadPadButton(menuPad, binding.Button);
        const ButtonSample modifier = ReadPadButton(menuPad, binding.Modifier);
        const std::size_t index = static_cast<std::size_t>(binding.Action);
        const bool isComboPreviouslyActive = m_ActiveGamepadCombos[index];
        // 修飾キーを押したまま主ボタンを押した時に開始する。
        const bool isComboActive = modifier.IsDown && button.IsDown && (isComboPreviouslyActive || !button.IsPrevious);
        m_ActiveGamepadCombos[index] = isComboActive;
        padActions[index] = {isComboActive, isComboPreviouslyActive};
        if (isComboActive)
        {
            m_ConsumedGamepadButtons |= static_cast<std::uint32_t>(binding.Button);
        }
    }
    for (const GamepadBinding& binding : kGamepadBindings)
    {
        if (binding.Modifier != kNoGamepadButton)
        {
            continue;
        }

        if ((m_ConsumedGamepadButtons & static_cast<std::uint32_t>(binding.Button)) == 0)
        {
            padActions[static_cast<std::size_t>(binding.Action)] = ReadPadButton(menuPad, binding.Button);
        }
    }
    SetButton(InputAction::PodFireToggle, ReadGameKey(input, isKeyboardCaptured, VK_TAB), padActions[static_cast<std::size_t>(InputAction::PodFireToggle)]);
    SetButton(InputAction::Interact, ReadGameKey(input, isKeyboardCaptured, 'F'), padActions[static_cast<std::size_t>(InputAction::Interact)]);
    SetButton(InputAction::LockOn, ReadGameKey(input, isKeyboardCaptured, 'Q'), lockTrigger);
    SetButton(InputAction::PodProgram, ReadGameKey(input, isKeyboardCaptured, 'R'), padActions[static_cast<std::size_t>(InputAction::PodProgram)]);
    SetButton(InputAction::Special1, ReadGameKey(input, isKeyboardCaptured, 'E'), padActions[static_cast<std::size_t>(InputAction::Special1)]);
    SetButton(InputAction::CameraReset, AnyOf(ReadGameKey(input, isKeyboardCaptured, 'C'), middleMouse), padActions[static_cast<std::size_t>(InputAction::CameraReset)]);
    SetButton(InputAction::SelfDestruct, ReadGameKey(input, isKeyboardCaptured, 'B'), padActions[static_cast<std::size_t>(InputAction::SelfDestruct)]);
    // 道具とライトは入力だけを予約し、UI や動作はまだ実装しない。
    SetButton(InputAction::UseItem, ReadGameKey(input, isKeyboardCaptured, '1'), padActions[static_cast<std::size_t>(InputAction::UseItem)]);
    SetButton(InputAction::ToggleLight, ReadGameKey(input, isKeyboardCaptured, '2'), padActions[static_cast<std::size_t>(InputAction::ToggleLight)]);
    SetButton(InputAction::ItemSlotLeft, ReadGameKey(input, isKeyboardCaptured, '3'), padActions[static_cast<std::size_t>(InputAction::ItemSlotLeft)]);
    SetButton(InputAction::ItemSlotRight, ReadGameKey(input, isKeyboardCaptured, '4'), padActions[static_cast<std::size_t>(InputAction::ItemSlotRight)]);
    // Shift と RT は同じ Down/Pressed/Released を公開し、行動側で回避と継続走行を処理する。
    for (const GameplayBinding& binding : kGameplayBindings)
    {
        const ButtonSample keyboard = (binding.Key == VK_SHIFT) ? shift : ReadGameKey(input, isKeyboardCaptured, binding.Key);
        const ButtonSample mouseButton = (!isMouseCaptured && binding.Mouse != kNoMouse) ? ReadMouseButton(input, binding.Mouse) : ButtonSample{};
        SetButton(binding.Action, AnyOf(keyboard, mouseButton), binding.IsRightTriggerPressed ? trigger : padActions[static_cast<std::size_t>(binding.Action)]);
    }
    SetButton(InputAction::Pause, AnyOf(ReadGameKey(input, isKeyboardCaptured, 'P'), ReadGameKey(input, isKeyboardCaptured, VK_ESCAPE)), ReadPadButton(menuPad, InputAPI::GameInputGamepadMenu));
    // タイトルからゲーム、リザルトからタイトルへ進む共通の決定。Esc はタイトルの終了と重なるので含めない。
    SetButton(InputAction::StartGame, AnyOf(ReadGameKey(input, isKeyboardCaptured, 'P'), ReadGameKey(input, isKeyboardCaptured, VK_RETURN)),
        AnyOf(ReadPadButton(menuPad, InputAPI::GameInputGamepadMenu), ReadPadButton(menuPad, InputAPI::GameInputGamepadA)));
    SetButton(InputAction::Quit, ReadGameKey(input, isKeyboardCaptured, VK_ESCAPE));
    SetButton(InputAction::MenuUp, AnyOf(ReadGameKey(input, isKeyboardCaptured, VK_UP), ReadGameKey(input, isKeyboardCaptured, 'W')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadUp));
    SetButton(InputAction::MenuDown, AnyOf(ReadGameKey(input, isKeyboardCaptured, VK_DOWN), ReadGameKey(input, isKeyboardCaptured, 'S')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadDown));
    SetButton(InputAction::MenuLeft, AnyOf(ReadGameKey(input, isKeyboardCaptured, VK_LEFT), ReadGameKey(input, isKeyboardCaptured, 'A')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadLeft));
    SetButton(InputAction::MenuRight, AnyOf(ReadGameKey(input, isKeyboardCaptured, VK_RIGHT), ReadGameKey(input, isKeyboardCaptured, 'D')), ReadPadButton(menuPad, InputAPI::GameInputGamepadDPadRight));
    SetButton(InputAction::MenuConfirm, ReadGameKey(input, isKeyboardCaptured, VK_RETURN), ReadPadButton(menuPad, InputAPI::GameInputGamepadA));
    SetButton(InputAction::MenuBack, {}, ReadPadButton(menuPad, InputAPI::GameInputGamepadB));
    SetButton(InputAction::MenuPreviousPage, ReadGameKey(input, isKeyboardCaptured, 'Q'), ReadPadButton(menuPad, InputAPI::GameInputGamepadLeftShoulder));
    SetButton(InputAction::MenuNextPage, ReadGameKey(input, isKeyboardCaptured, 'E'), ReadPadButton(menuPad, InputAPI::GameInputGamepadRightShoulder));
    SetButton(InputAction::MenuResetItem, ReadGameKey(input, isKeyboardCaptured, 'R'), ReadPadButton(menuPad, InputAPI::GameInputGamepadY));
    SetButton(InputAction::MenuResetPage, ReadGameKey(input, isKeyboardCaptured, 'T'), ReadPadButton(menuPad, InputAPI::GameInputGamepadX));
    SetButton(InputAction::MenuToggleHud, ReadGameKey(input, isKeyboardCaptured, 'H'), ReadPadButton(menuPad, InputAPI::GameInputGamepadY));
}

bool InputActions::IsActionAvailable(InputAction action) const
{
    if (action >= InputAction::Move && action <= InputAction::ItemSlotRight)
    {
        return m_InputMode == InputMode::Player;
    }
    if (action >= InputAction::StartGame && action <= InputAction::MenuToggleHud)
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

std::optional<GamepadControl> InputActions::GetGamepadHintControl(InputAction action)
{
    if (action == InputAction::Move) return GamepadControl::LeftStick;
    for (const GameplayBinding& binding : kGameplayBindings)
    {
        if (binding.Action == action && binding.IsRightTriggerPressed) return GamepadControl::ZR;
    }
    for (const GamepadBinding& binding : kGamepadBindings)
    {
        if (binding.Action != action || binding.Modifier != kNoGamepadButton)
        {
            continue;
        }
        if (binding.Button == InputAPI::GameInputGamepadA) return GamepadControl::A;
        if (binding.Button == InputAPI::GameInputGamepadX) return GamepadControl::X;
        if (binding.Button == InputAPI::GameInputGamepadY) return GamepadControl::Y;
        break;
    }
    return std::nullopt;
}

void InputActions::GetBindingSources(InputAction action, std::vector<InputBindingSource>& outSources) const
{
    outSources.clear();
    if (!IsActionAvailable(action)) return;

    if (action == InputAction::Move)
    {
        if (m_IsKeyboardAvailable)
        {
            outSources.push_back({InputSource::Keys, {static_cast<wchar_t>(kMoveForward), static_cast<wchar_t>(kMoveLeft),
                static_cast<wchar_t>(kMoveBackward), static_cast<wchar_t>(kMoveRight)}});
        }
        if (m_IsGamepadAvailable)
        {
            outSources.push_back({InputSource::LeftStick, {}});
        }
        return;
    }
    for (const GameplayBinding& binding : kGameplayBindings)
    {
        if (binding.Action != action)
        {
            continue;
        }
        if (m_IsKeyboardAvailable)
        {
            if (binding.Key == VK_SPACE)
            {
                outSources.push_back({InputSource::Space, {}});
            }
            else if (binding.Key == VK_SHIFT)
            {
                outSources.push_back({InputSource::Shift, {}});
            }
            else
            {
                outSources.push_back({InputSource::Keys, std::wstring(1, static_cast<wchar_t>(binding.Key))});
            }
        }
        if (m_IsMouseAvailable)
        {
            if (binding.Mouse == InputAPI::GameInputMouseLeftButton)
            {
                outSources.push_back({InputSource::MouseLeft, {}});
            }
            else if (binding.Mouse == InputAPI::GameInputMouseRightButton)
            {
                outSources.push_back({InputSource::MouseRight, {}});
            }
        }
        if (m_IsGamepadAvailable && binding.IsRightTriggerPressed)
        {
            outSources.push_back({InputSource::IsRightTriggerPressed, {}});
        }
        break;
    }
    if (m_IsGamepadAvailable)
    {
        for (const GamepadBinding& binding : kGamepadBindings)
        {
            if (binding.Action != action || binding.Modifier != kNoGamepadButton)
            {
                continue;
            }

            const wchar_t* name = nullptr;
            if (binding.Button == InputAPI::GameInputGamepadA)
            {
                name = L"A";
            }
            else if (binding.Button == InputAPI::GameInputGamepadX)
            {
                name = L"X";
            }
            else if (binding.Button == InputAPI::GameInputGamepadY)
            {
                name = L"Y";
            }
            if (name)
            {
                outSources.push_back({InputSource::Keys, name});
            }
            break;
        }
    }
}

void InputActions::Shutdown()
{
    m_States = {};
    m_InputMode = InputMode::Player;
    m_IsKeyboardAvailable = m_IsMouseAvailable = m_IsGamepadAvailable = false;
    m_RightStick = Vector2::Zero;
    m_PreviousRightStick = Vector2::Zero;
    m_LeftStickSnapback = {};
    m_RightStickSnapback = {};
    m_ConsumedGamepadButtons = 0;
    m_ActiveGamepadCombos = {};
}
