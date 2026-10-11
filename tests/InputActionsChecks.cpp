#include <Windows.h>
#include <GameInput.h>
#include <wrl/client.h>
#include <SimpleMath.h>
#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>

// ハードウェア読み取り後の状態を用意し、実機とウィンドウを使わずに検査する。
#define private public
#include "InputManager.h"
#undef private
#include "InputActions.h"
#include "FreeCameraController.h"
#include "../src/InputManager.cpp"

// この検査では GameInput サービスへの接続を行わない。
HRESULT WINAPI GameInput::v3::GameInputInitialize(REFIID, LPVOID* result)
{
    *result = nullptr;
    return E_NOTIMPL;
}

using namespace DirectX::SimpleMath;
using namespace InputAPI;

namespace
{
bool Near(float left, float right)
{
    return std::abs(left - right) < 0.00001f;
}

void CheckVector(const Vector3& actual, const Vector3& expected)
{
    assert(Near(actual.x, expected.x));
    assert(Near(actual.y, expected.y));
    assert(Near(actual.z, expected.z));
}
}

int main()
{
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    InputManager hardware;
    hardware.SetActive(true);
    const auto actions = InputActions::GetInstance();
    assert(actions == InputActions::GetInstance());
    const auto clearHardware = [&]
    {
        actions->Shutdown();
        hardware.m_TransitionsResetThisFrame = false;
        hardware.m_Keys.fill(false);
        hardware.m_PreviousKeys.fill(false);
        hardware.m_Mouse = {};
        hardware.m_PreviousMouseButtons = GameInputMouseNone;
        hardware.m_Controllers.clear();
    };

    // 押下、長押し、解放は生の比較状態を引き継ぎ、全利用側に同じ値を返す。
    hardware.m_Keys[VK_F2] = hardware.m_Keys[VK_F3] = hardware.m_Keys['0'] = true;
    actions->Update(hardware);
    for (const auto action : {InputAction::CycleDebugView, InputAction::TogglePerformance, InputAction::NextScene})
    {
        assert(actions->IsDown(action) && actions->IsPressed(action));
        assert(actions->IsPressed(action) && !actions->IsReleased(action));
        CheckVector(actions->GetValue(action), Vector3(1.0f, 0.0f, 0.0f));
    }
    hardware.m_PreviousKeys = hardware.m_Keys;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::NextScene) && !actions->IsPressed(InputAction::NextScene));
    hardware.m_Keys.fill(false);
    actions->Update(hardware);
    assert(actions->IsReleased(InputAction::NextScene) && !actions->IsDown(InputAction::NextScene));

    // フォーカス喪失時は全信号を消し、復帰時の押しっぱなしを新しい押下にしない。
    hardware.SetActive(false);
    actions->Update(hardware);
    assert(!actions->IsPressed(InputAction::NextScene) && !actions->IsReleased(InputAction::NextScene));
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3::Zero);
    hardware.SetActive(true);
    hardware.m_Keys['0'] = hardware.m_PreviousKeys['0'] = true;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::NextScene) && !actions->IsPressed(InputAction::NextScene));

    clearHardware();
    hardware.m_Keys['D'] = hardware.m_Keys['Q'] = hardware.m_Keys['W'] = true;
    hardware.m_Controllers.resize(3);
    hardware.m_Controllers[0].m_Input.Kind = GameInputKindController;
    auto& gamepad = hardware.m_Controllers[1].m_Input;
    gamepad.Kind = GameInputKindGamepad;
    gamepad.Gamepad.leftThumbstickX = 0.8f;
    gamepad.Gamepad.leftThumbstickY = 0.6f;
    gamepad.Gamepad.rightThumbstickX = 0.1f;
    gamepad.Gamepad.rightThumbstickY = -0.5f;
    gamepad.Gamepad.leftTrigger = 0.25f;
    gamepad.Gamepad.rightTrigger = 0.75f;
    hardware.m_Controllers[2].m_Input.Kind = GameInputKindGamepad;
    hardware.m_Controllers[2].m_Input.Gamepad.leftThumbstickX = -1.0f;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3(1.8f, 1.5f, 1.6f));
    CheckVector(actions->GetValue(InputAction::CameraMove, false), Vector3(1.0f, 1.0f, 1.0f));
    CheckVector(actions->GetValue(InputAction::CameraLook), Vector3(0.0f, -0.5f, 0.0f));
    CheckVector(actions->GetValue(InputAction::CameraLook, false), Vector3::Zero);
    gamepad.Gamepad.leftThumbstickX = 0.15f;
    gamepad.Gamepad.leftThumbstickY = -0.149f;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3(1.15f, 1.5f, 1.0f));
    // 装置を外した次の変換では、前回の軸入力を持ち越さない。
    hardware.m_Controllers.clear();
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3(1.0f, 1.0f, 1.0f));
    hardware.m_Keys['A'] = hardware.m_Keys['E'] = hardware.m_Keys['S'] = true;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3::Zero);

    // Ctrl + 左ドラッグ、Alt による無効化、マウス上下の符号を確認する。
    clearHardware();
    hardware.m_Keys[VK_CONTROL] = true;
    hardware.m_Mouse.State.buttons = GameInputMouseLeftButton;
    hardware.m_Mouse.DeltaX = 20;
    hardware.m_Mouse.DeltaY = -10;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraLookDelta), Vector3(20.0f, 10.0f, 0.0f));
    hardware.m_Keys[VK_MENU] = true;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraLookDelta), Vector3::Zero);
    hardware.m_Keys[VK_MENU] = false;
    hardware.m_Mouse.State.buttons = GameInputMouseNone;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraLookDelta), Vector3::Zero);
    hardware.m_Mouse.State.buttons = GameInputMouseLeftButton;
    hardware.m_Keys[VK_CONTROL] = false;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraLookDelta), Vector3::Zero);

    // 実際の相機利用側が、斜め移動の速度と従来の感度を保つことを確認する。
    clearHardware();
    hardware.m_Keys['W'] = hardware.m_Keys['D'] = true;
    actions->Update(hardware);
    Camera camera;
    assert(camera.SetView(Vector3::Zero, Vector3::UnitZ));
    FreeCameraController controller;
    controller.ResetFromCamera(camera);
    controller.Update(camera, 0.5f);
    const float diagonal = 3.0f / std::sqrt(2.0f);
    CheckVector(camera.GetPosition(), Vector3(diagonal, 0.0f, diagonal));

    clearHardware();
    hardware.m_Keys[VK_CONTROL] = true;
    hardware.m_Mouse.State.buttons = GameInputMouseLeftButton;
    hardware.m_Mouse.DeltaX = 20;
    hardware.m_Mouse.DeltaY = -10;
    actions->Update(hardware);
    controller.SetGamepadEnabled(false);
    for (const float seconds : {0.01f, 0.02f})
    {
        assert(camera.SetView(Vector3::Zero, Vector3::UnitZ));
        controller.ResetFromCamera(camera);
        controller.Update(camera, seconds);
        CheckVector(camera.GetTarget(), Vector3(std::sin(0.1f) * std::cos(0.05f),
            std::sin(0.05f), std::cos(0.1f) * std::cos(0.05f)));
    }

    clearHardware();
    hardware.m_Controllers.resize(1);
    auto& pad = hardware.m_Controllers[0].m_Input;
    pad.Kind = GameInputKindGamepad;
    pad.Gamepad.leftThumbstickX = 0.5f;
    pad.Gamepad.rightThumbstickX = 0.5f;
    actions->Update(hardware);
    assert(camera.SetView(Vector3::Zero, Vector3::UnitZ));
    controller.ResetFromCamera(camera);
    controller.Update(camera, 1.0f);
    CheckVector(camera.GetPosition(), Vector3::Zero);
    CheckVector(camera.GetTarget(), Vector3::UnitZ);
    controller.SetGamepadEnabled(true);
    controller.Update(camera, 1.0f);
    CheckVector(camera.GetPosition(), Vector3(3.0f * std::cos(1.1f), 0.0f, -3.0f * std::sin(1.1f)));
    CheckVector(camera.GetTarget() - camera.GetPosition(), Vector3(std::sin(1.1f), 0.0f, std::cos(1.1f)));

    // 全プレイヤーボタンで、押下・長押し・解放を区別する。
    struct ButtonCase
    {
        InputAction Action;
        std::uint8_t Key;
    };
    const ButtonCase buttons[] = {
        {InputAction::ToggleCameraMode, VK_F1},
        {InputAction::Walk, VK_CONTROL}, {InputAction::Dash, VK_SHIFT},
        {InputAction::Jump, VK_SPACE}, {InputAction::PodFireToggle, VK_TAB},
        {InputAction::Interact, 'E'}, {InputAction::LightAttack, 'H'},
        {InputAction::HeavyAttack, 'U'}, {InputAction::LockOn, 'Q'},
        {InputAction::PodProgram, '1'}, {InputAction::CameraReset, 'C'},
        {InputAction::SelfDestruct, 'B'}, {InputAction::Pause, 'P'},
        {InputAction::ToggleLight, '2'}
    };
    for (const auto& button : buttons)
    {
        clearHardware();
        hardware.m_Keys[button.Key] = true;
        actions->Update(hardware);
        assert(actions->IsDown(button.Action) && actions->IsPressed(button.Action));
        assert(!actions->IsReleased(button.Action));
        CheckVector(actions->GetValue(button.Action), Vector3(1.0f, 0.0f, 0.0f));
        hardware.m_PreviousKeys = hardware.m_Keys;
        actions->Update(hardware);
        assert(actions->IsDown(button.Action) && !actions->IsPressed(button.Action));
        hardware.m_Keys.fill(false);
        actions->Update(hardware);
        assert(!actions->IsDown(button.Action) && actions->IsReleased(button.Action));
    }

    // 同じ操作の別名キーを合算してから比較し、持ち替えで再押下を出さない。
    struct MouseAliasCase
    {
        InputAction Action;
        std::uint8_t Key;
        GameInputMouseButtons Mouse;
    };
    const MouseAliasCase aliases[] = {
        {InputAction::LightAttack, 'H', GameInputMouseLeftButton},
        {InputAction::HeavyAttack, 'U', GameInputMouseRightButton},
        {InputAction::CameraReset, 'C', GameInputMouseMiddleButton}
    };
    for (const auto& alias : aliases)
    {
        clearHardware();
        hardware.m_Keys[alias.Key] = true;
        actions->Update(hardware);
        assert(actions->IsPressed(alias.Action));
        hardware.m_PreviousKeys = hardware.m_Keys;
        hardware.m_Keys.fill(false);
        hardware.m_Mouse.State.buttons = alias.Mouse;
        actions->Update(hardware);
        assert(actions->IsDown(alias.Action) && !actions->IsPressed(alias.Action) && !actions->IsReleased(alias.Action));
        hardware.m_PreviousKeys = hardware.m_Keys;
        hardware.m_PreviousMouseButtons = alias.Mouse;
        hardware.m_Mouse.State.buttons = GameInputMouseNone;
        actions->Update(hardware);
        assert(actions->IsReleased(alias.Action));
    }
    clearHardware();
    hardware.m_Keys['P'] = true;
    actions->Update(hardware);
    hardware.m_PreviousKeys = hardware.m_Keys;
    hardware.m_Keys['P'] = false;
    hardware.m_Keys[VK_ESCAPE] = true;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::Pause) && !actions->IsPressed(InputAction::Pause));

    // ジャンプ長押しと Shift+Space は独立信号。行動側が接地・優先順位を判断する。
    clearHardware();
    hardware.m_Keys[VK_LSHIFT] = hardware.m_Keys[VK_SPACE] = true;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::PodJump) && actions->IsPressed(InputAction::Jump));
    assert(actions->IsDown(InputAction::Dash));
    hardware.m_PreviousKeys = hardware.m_Keys;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::Jump) && actions->IsDown(InputAction::PodJump));
    assert(!actions->IsPressed(InputAction::Jump) && !actions->IsPressed(InputAction::PodJump));
    hardware.m_Keys[VK_SPACE] = false;
    actions->Update(hardware);
    assert(actions->IsReleased(InputAction::Jump) && actions->IsReleased(InputAction::PodJump));
    assert(actions->IsDown(InputAction::Dash));
    clearHardware();
    hardware.m_Keys[VK_RCONTROL] = hardware.m_Keys[VK_SPACE] = true;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::Walk) && !actions->IsDown(InputAction::PodJump));
    hardware.m_Mouse.State.buttons = GameInputMouseLeftButton;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::PodRelease));

    clearHardware();
    hardware.m_Keys['Q'] = true;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::LockOn));
    assert(!actions->IsDown(InputAction::LockTargetPrevious));
    hardware.m_PreviousKeys = hardware.m_Keys;
    hardware.m_Keys[VK_LEFT] = true;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::LockTargetPrevious));
    assert(!actions->IsPressed(InputAction::LockOn));
    hardware.m_PreviousKeys = hardware.m_Keys;
    hardware.m_Keys[VK_LEFT] = false;
    hardware.m_Keys[VK_RIGHT] = true;
    actions->Update(hardware);
    assert(actions->IsReleased(InputAction::LockTargetPrevious));
    assert(actions->IsPressed(InputAction::LockTargetNext));
    clearHardware();
    hardware.m_Keys[VK_LEFT] = hardware.m_Keys[VK_RIGHT] = true;
    actions->Update(hardware);
    assert(!actions->IsDown(InputAction::LockTargetPrevious) && !actions->IsDown(InputAction::LockTargetNext));

    // 低優先度の道具入力だけを予約し、自動走行・装備変更・Del は追加しない。
    clearHardware();
    hardware.m_Keys[VK_LMENU] = hardware.m_Keys[VK_DOWN] = true;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::UseItem));
    clearHardware();
    hardware.m_Mouse.WheelY = -120;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::UseItem));
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::UseItem));
    clearHardware();
    hardware.m_Keys['R'] = hardware.m_Keys[VK_DELETE] = true;
    hardware.m_Keys[VK_MENU] = hardware.m_Keys[VK_UP] = true;
    hardware.m_Mouse.WheelY = 120;
    actions->Update(hardware);
    for (std::size_t index = 0; index < static_cast<std::size_t>(InputAction::Count); ++index)
        assert(!actions->IsPressed(static_cast<InputAction>(index)));

    clearHardware();
    hardware.m_Keys['W'] = hardware.m_Keys['D'] = true;
    hardware.m_Keys[VK_CONTROL] = true;
    actions->Update(hardware);
    const float axis = 1.0f / std::sqrt(2.0f);
    CheckVector(actions->GetValue(InputAction::Move), Vector3(axis, 0.0f, axis));
    assert(actions->IsDown(InputAction::Walk));
    hardware.m_Keys['A'] = hardware.m_Keys['S'] = true;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::Move), Vector3::Zero);

    clearHardware();
    hardware.m_Keys['I'] = hardware.m_Keys['L'] = true;
    hardware.m_Mouse.DeltaX = 20;
    hardware.m_Mouse.DeltaY = -10;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraLook, false), Vector3(1.0f, 1.0f, 0.0f));
    CheckVector(actions->GetValue(InputAction::MouseLookDelta), Vector3(20.0f, 10.0f, 0.0f));
    CheckVector(actions->GetValue(InputAction::CameraLookDelta), Vector3::Zero);
    assert(camera.SetView(Vector3::Zero, Vector3::UnitZ));
    controller.ResetFromCamera(camera);
    controller.SetGamepadEnabled(false);
    controller.Update(camera, 0.02f);
    const float angle = 2.2f * 0.02f;
    CheckVector(camera.GetTarget(), Vector3(std::sin(angle) * std::cos(angle),
        std::sin(angle), std::cos(angle) * std::cos(angle)));
    hardware.m_Keys['J'] = hardware.m_Keys['K'] = true;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraLook), Vector3::Zero);

    // RT と Shift は同じ閾値付きボタン操作になり、装置間の持ち替えで再押下しない。
    clearHardware();
    hardware.m_Controllers.resize(1);
    auto& dashPad = hardware.m_Controllers[0].m_Input;
    dashPad.Kind = GameInputKindGamepad;
    dashPad.Gamepad.rightTrigger = 0.49f;
    dashPad.Gamepad.leftThumbstickX = 0.3f;
    actions->Update(hardware);
    assert(!actions->IsDown(InputAction::Dash));
    CheckVector(actions->GetValue(InputAction::Move), Vector3(0.3f, 0.0f, 0.0f));
    hardware.m_Keys['L'] = true;
    dashPad.Gamepad.rightThumbstickX = 0.8f;
    actions->Update(hardware);
    CheckVector(actions->GetValue(InputAction::CameraLook), Vector3(1.0f, 0.0f, 0.0f));
    hardware.m_Keys.fill(false);
    dashPad.Gamepad.rightThumbstickX = 0.0f;
    // 生のゲームパッドボタンも、新しい前回状態で従来の比較を保つ。
    dashPad.Gamepad.buttons = GameInputGamepadX;
    assert(dashPad.IsGamepadButtonPressed(GameInputGamepadX));
    dashPad.PreviousGamepad = dashPad.Gamepad;
    assert(!dashPad.IsGamepadButtonPressed(GameInputGamepadX));
    dashPad.Gamepad.buttons = GameInputGamepadNone;
    assert(dashPad.IsGamepadButtonReleased(GameInputGamepadX));
    dashPad.PreviousGamepad = dashPad.Gamepad;
    dashPad.Gamepad.rightTrigger = 0.5f;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::Dash));
    CheckVector(actions->GetValue(InputAction::Dash), Vector3(1.0f, 0.0f, 0.0f));
    CheckVector(actions->GetValue(InputAction::Dash, false), Vector3::Zero);
    dashPad.PreviousGamepad = dashPad.Gamepad;
    dashPad.Gamepad.rightTrigger = 0.9f;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::Dash) && !actions->IsPressed(InputAction::Dash));
    dashPad.PreviousGamepad = dashPad.Gamepad;
    dashPad.Gamepad.rightTrigger = 0.0f;
    hardware.m_Keys[VK_RSHIFT] = true;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::Dash) && !actions->IsPressed(InputAction::Dash));
    assert(!actions->IsReleased(InputAction::Dash));
    hardware.m_PreviousKeys = hardware.m_Keys;
    hardware.m_Keys.fill(false);
    dashPad.PreviousGamepad = dashPad.Gamepad;
    actions->Update(hardware);
    assert(actions->IsReleased(InputAction::Dash));

    // RT を保持した装置の切断でも Dash を解放し、新しい装置の状態へ移る。
    hardware.m_PreviousKeys = hardware.m_Keys;
    dashPad.Gamepad.rightTrigger = 0.8f;
    dashPad.PreviousGamepad = {};
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::Dash));
    hardware.m_Controllers.clear();
    actions->Update(hardware);
    assert(actions->IsReleased(InputAction::Dash) && !actions->IsDown(InputAction::Dash));
    actions->Update(hardware);
    assert(!actions->IsReleased(InputAction::Dash));
    hardware.m_Controllers.resize(1);
    auto& resumedPad = hardware.m_Controllers[0].m_Input;
    resumedPad.Kind = GameInputKindGamepad;

    // 復帰基準ではトリガーやキーが押されていても Pressed を出さない。
    hardware.m_Keys[VK_SPACE] = hardware.m_Keys['H'] = true;
    hardware.m_PreviousKeys = hardware.m_Keys;
    resumedPad.Gamepad.rightTrigger = 0.8f;
    resumedPad.PreviousGamepad = resumedPad.Gamepad;
    actions->Update(hardware);
    assert(actions->IsDown(InputAction::Dash) && !actions->IsPressed(InputAction::Dash));
    assert(actions->IsDown(InputAction::Jump) && !actions->IsPressed(InputAction::Jump));
    assert(actions->IsDown(InputAction::LightAttack) && !actions->IsPressed(InputAction::LightAttack));
    hardware.SetActive(false);
    actions->Update(hardware);
    assert(resumedPad.Gamepad.rightTrigger == 0.0f && resumedPad.PreviousGamepad.rightTrigger == 0.0f);
    for (std::size_t index = 0; index < static_cast<std::size_t>(InputAction::Count); ++index)
    {
        const auto action = static_cast<InputAction>(index);
        assert(!actions->IsDown(action) && !actions->IsPressed(action) && !actions->IsReleased(action));
        CheckVector(actions->GetValue(action), Vector3::Zero);
    }

    // 一度も停止フレームを挟まず失焦・復帰しても、以前の押下から解放を作らない。
    hardware.SetActive(true);
    hardware.m_TransitionsResetThisFrame = false;
    hardware.m_Keys['H'] = true;
    actions->Update(hardware);
    assert(actions->IsPressed(InputAction::LightAttack));
    hardware.SetActive(false);
    hardware.SetActive(true);
    actions->Update(hardware);
    assert(hardware.DidResetTransitions());
    assert(!actions->IsDown(InputAction::LightAttack) && !actions->IsReleased(InputAction::LightAttack));

    // 数値編集や UI クリックをゲーム操作へ流さず、F3 とゲームパッドは維持する。
    clearHardware();
    hardware.SetActive(true);
    hardware.m_Keys['0'] = hardware.m_Keys['W'] = hardware.m_Keys[VK_SPACE] = true;
    hardware.m_Keys[VK_F2] = hardware.m_Keys[VK_F3] = true;
    hardware.m_Mouse.State.buttons = GameInputMouseLeftButton;
    hardware.m_Mouse.DeltaX = 20;
    hardware.m_Mouse.DeltaY = 10;
    hardware.m_Mouse.WheelY = -1;
    actions->Update(hardware, true, true);
    assert(!actions->IsPressed(InputAction::NextScene));
    assert(!actions->IsDown(InputAction::Jump));
    assert(!actions->IsDown(InputAction::LightAttack));
    assert(!actions->IsPressed(InputAction::UseItem));
    assert(actions->IsPressed(InputAction::TogglePerformance));
    assert(actions->IsPressed(InputAction::CycleDebugView));
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3::Zero);
    CheckVector(actions->GetValue(InputAction::MouseLookDelta), Vector3::Zero);
    hardware.m_PreviousKeys = hardware.m_Keys;
    hardware.m_PreviousMouseButtons = hardware.m_Mouse.State.buttons;
    actions->Update(hardware, false, false);
    assert(!actions->IsPressed(InputAction::NextScene));
    assert(!actions->IsPressed(InputAction::Jump));
    assert(!actions->IsPressed(InputAction::LightAttack));
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3(0.0f, 0.0f, 1.0f));
    CheckVector(actions->GetValue(InputAction::MouseLookDelta), Vector3(20.0f, -10.0f, 0.0f));
    hardware.m_Controllers.resize(1);
    auto& uiPad = hardware.m_Controllers[0].m_Input;
    uiPad.Kind = GameInputKindGamepad;
    uiPad.Gamepad.leftThumbstickX = 0.8f;
    uiPad.Gamepad.rightTrigger = 0.7f;
    actions->Update(hardware, true, true);
    CheckVector(actions->GetValue(InputAction::Move), Vector3(0.8f, 0.0f, 0.0f));
    assert(actions->IsDown(InputAction::Dash));

    // UI のドラッグ中は視点を固定し、場面側に戻れば Ctrl + 左ドラッグを再開する。
    clearHardware();
    hardware.m_Keys[VK_CONTROL] = true;
    hardware.m_Mouse.State.buttons = GameInputMouseLeftButton;
    hardware.m_Mouse.DeltaX = 20;
    hardware.m_Mouse.DeltaY = -10;
    assert(camera.SetView(Vector3::Zero, Vector3::UnitZ));
    controller.ResetFromCamera(camera);
    actions->Update(hardware, false, true);
    CheckVector(actions->GetValue(InputAction::CameraLookDelta), Vector3::Zero);
    controller.Update(camera, 0.01f);
    CheckVector(camera.GetTarget(), Vector3::UnitZ);
    hardware.m_PreviousKeys = hardware.m_Keys;
    hardware.m_PreviousMouseButtons = hardware.m_Mouse.State.buttons;
    actions->Update(hardware, false, false);
    CheckVector(actions->GetValue(InputAction::CameraLookDelta), Vector3(20.0f, 10.0f, 0.0f));
    controller.Update(camera, 0.01f);
    CheckVector(camera.GetTarget(), Vector3(std::sin(0.1f) * std::cos(0.05f),
        std::sin(0.05f), std::cos(0.1f) * std::cos(0.05f)));

    actions->Shutdown();
    CheckVector(actions->GetValue(InputAction::CameraMove), Vector3::Zero);
    assert(!actions->IsDown(InputAction::NextScene));
    std::cout << "Input action mapping and camera checks passed.\n";
}
