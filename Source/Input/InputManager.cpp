#include "Input/InputManager.h"

#include <algorithm>

using namespace InputAPI;
using Microsoft::WRL::ComPtr;

// ===== 準備 =====

std::shared_ptr<InputManager> InputManager::GetInstance()
{
    static std::shared_ptr<InputManager> instance(new InputManager());
    return instance;
}

InputManager::~InputManager()
{
    Shutdown();
}

HRESULT InputManager::Initialize()
{
    if (m_GameInput)
    {
        return S_OK;
    }
    HRESULT result = GameInputCreate(m_GameInput.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    // 複数のキーボードとマウスは、種類ごとに一つの入力として集約する。
    result = m_GameInput->CreateAggregateDevice(GameInputKindKeyboard, &m_KeyboardId);
    if (SUCCEEDED(result))
    {
        result = m_GameInput->FindDeviceFromId(&m_KeyboardId, m_KeyboardDevice.GetAddressOf());
    }
    if (SUCCEEDED(result))
    {
        result = m_GameInput->CreateAggregateDevice(GameInputKindMouse, &m_MouseId);
    }
    if (SUCCEEDED(result))
    {
        result = m_GameInput->FindDeviceFromId(&m_MouseId, m_MouseDevice.GetAddressOf());
    }
    // 接続済みの装置の列挙と、その後の接続・切断通知を登録する。
    // this は通知関数の context として受け取り、InputManager に戻すために使う。
    if (SUCCEEDED(result))
    {
        result = m_GameInput->RegisterDeviceCallback(
            nullptr,
            GameInputKindController | GameInputKindGamepad | GameInputKindArcadeStick |
            GameInputKindFlightStick | GameInputKindRacingWheel,
            this,
            DeviceChanged,
            &m_DeviceCallback);
    }
    if (FAILED(result))
    {
        Shutdown();
    }
    return result;
}

void InputManager::SetActive(bool isActive)
{
    if (m_IsActive == isActive)
    {
        return;
    }
    // 切り替えの両方向でキャッシュを消し、以前の押下や移動を持ち越さない。
    m_IsActive = isActive;
    m_IsTransitionResetPending = true;
    m_IsTransitionResetThisFrame = true;
    m_IsMouseReadingAvailable = false;
    m_Keys.fill(false);
    m_PreviousKeys.fill(false);
    m_Mouse = {};
    m_PreviousMouseButtons = GameInputMouseNone;
    for (InputManager::Controller& controller : m_Controllers)
    {
        ControllerInput& input = controller.m_Input;
        input.Gamepad = {};
        input.PreviousGamepad = {};
    }
    // 失焦中は Game の更新が続くとは限らないため、ここで止める。
    SetVibration(0.0f, 0.0f);
}

void InputManager::SetVibration(float lowFrequency, float highFrequency)
{
    bool isTargetNeeded = m_IsActive;
    for (InputManager::Controller& controller : m_Controllers)
    {
        GameInputRumbleParams vibration{};
        if (isTargetNeeded && (controller.m_Input.Kind & GameInputKindGamepad) != 0)
        {
            isTargetNeeded = false;
            vibration.lowFrequency = std::clamp(lowFrequency, 0.0f, 1.0f);
            vibration.highFrequency = std::clamp(highFrequency, 0.0f, 1.0f);
        }
        const GameInputRumbleParams& previous = controller.m_Vibration;
        if (vibration.lowFrequency == previous.lowFrequency && vibration.highFrequency == previous.highFrequency) continue;

        controller.m_Device->SetRumbleState(&vibration);
        controller.m_Vibration = vibration;
    }
}

// ===== 毎フレーム =====

void InputManager::Update()
{
    m_IsTransitionResetThisFrame = false;
    if (!m_GameInput)
    {
        return;
    }
    // 入力停止中も接続・切断は反映し、復帰時に装置一覧が古くならないようにする。
    ApplyDeviceChanges();
    if (!m_IsActive)
    {
        return;
    }
    // 最新状態を読み取る方式。フレーム間の全入力イベントを走査する処理ではない。
    ReadKeyboard();
    ReadMouse();
    ReadControllers();
    // フォーカス復帰時の押しっぱなしを、新しい押下として通知しない。
    if (m_IsTransitionResetPending)
    {
        m_IsTransitionResetThisFrame = true;
        // 現在と前回を等しくする。押しっぱなしの Down は残し、変化だけを抑える。
        m_PreviousKeys = m_Keys;
        m_PreviousMouseButtons = m_Mouse.State.buttons;
        m_Mouse.DeltaX = m_Mouse.DeltaY = m_Mouse.WheelX = m_Mouse.WheelY = 0;
        for (InputManager::Controller& controller : m_Controllers)
        {
            ControllerInput& input = controller.m_Input;
            input.PreviousGamepad = input.Gamepad;
        }
        m_IsTransitionResetPending = false;
    }
}

// ===== 終了 =====

void InputManager::Shutdown()
{
    if (m_GameInput)
    {
        if (m_DeviceCallback)
        {
            // 装置リストやキューを破棄する前に、通知の登録を解除する。
            m_GameInput->UnregisterCallback(m_DeviceCallback);
        }
        m_GameInput->DisableAggregateDevice(&m_KeyboardId);
        m_GameInput->DisableAggregateDevice(&m_MouseId);
    }
    m_DeviceCallback = 0;
    m_KeyboardDevice.Reset();
    m_MouseDevice.Reset();
    // 装置を手放す前に、鳴り続けないよう止める。
    SetVibration(0.0f, 0.0f);
    m_Controllers.clear();
    {
        std::lock_guard lock(m_DeviceMutex);
        m_DeviceChanges.clear();
    }
    m_GameInput.Reset();
    SetActive(false);
    m_IsTransitionResetPending = true;
    m_IsMouseReadingAvailable = false;
}

// ===== 細部 =====

void CALLBACK InputManager::DeviceChanged(
    GameInputCallbackToken,
    void* context,
    GameInputDeviceEvent deviceEvent,
    IGameInputDevice* device)
{
    if (deviceEvent != GameInputDeviceEventConnected && deviceEvent != GameInputDeviceEventDisconnected)
    {
        return;
    }
    // static 関数には this がないため、登録時に渡した context から取得する。
    InputManager& manager = *static_cast<InputManager*>(context);
    std::lock_guard lock(manager.m_DeviceMutex);
    // 非同期通知ではゲーム側の配列を変更しない。
    manager.m_DeviceChanges.push_back({ ComPtr<IGameInputDevice>(device),
        deviceEvent == GameInputDeviceEventConnected });
}

void InputManager::ApplyDeviceChanges()
{
    std::vector<DeviceChange> changes;
    {
        std::lock_guard lock(m_DeviceMutex);
        // キューをまとめて取り出し、装置リストの処理中はロックを保持しない。
        changes.swap(m_DeviceChanges);
    }
    for (const InputManager::DeviceChange& change : changes)
    {
        std::vector<Controller>::iterator found = std::find_if(
            m_Controllers.begin(),
            m_Controllers.end(),
            [&](const Controller& controller)
            { return controller.m_Device.Get() == change.Device.Get(); });
        if (change.IsConnected && found == m_Controllers.end())
        {
            const ComPtr<IGameInputDevice>& device = change.Device;
            if (!device) continue;

            Controller controller;
            controller.m_Device = device;
#if defined(_DEBUG)
            // 装置名は接続時に取得し、診断画面では保存した値を表示する。
            controller.m_VendorId = device->GetVendorId();
            controller.m_ProductId = device->GetProductId();
            const std::uint32_t nameBytes = device->GetDisplayName(0, nullptr);
            if (nameBytes > 0)
            {
                std::vector<char> name(static_cast<std::size_t>(nameBytes) + 2, '\0');
                device->GetDisplayName(nameBytes + 1, name.data());
                controller.m_DisplayName = name.data();
            }
#endif
            m_Controllers.push_back(std::move(controller));
        }
        else if (!change.IsConnected && found != m_Controllers.end())
        {
            m_Controllers.erase(found);
        }
    }
}

void InputManager::ReadKeyboard()
{
    // 現在値を比較用に保存し、GameInput が返した押下キーだけで新しい状態を作る。
    m_PreviousKeys = m_Keys;
    m_Keys.fill(false);
    ComPtr<IGameInputReading> reading;
    if (FAILED(m_GameInput->GetCurrentReading(GameInputKindKeyboard, m_KeyboardDevice.Get(), reading.GetAddressOf())))
    {
        return;
    }
    std::vector<GameInputKeyState> keys(reading->GetKeyCount());
    const std::uint32_t count = reading->GetKeyState(static_cast<std::uint32_t>(keys.size()), keys.data());
    for (std::uint32_t index = 0; index < count; ++index)
    {
        m_Keys[keys[index].virtualKey] = true;
    }
}

void InputManager::ReadMouse()
{
    const GameInput::v4::GameInputMouseState previous = m_Mouse.State;
    m_PreviousMouseButtons = previous.buttons;
    m_Mouse = {};
    ComPtr<IGameInputReading> reading;
    if (FAILED(m_GameInput->GetCurrentReading(GameInputKindMouse, m_MouseDevice.Get(), reading.GetAddressOf())) ||
        !reading->GetMouseState(&m_Mouse.State))
    {
        m_IsMouseReadingAvailable = false;
        return;
    }
    // 累積値そのものを移動量にせず、前回との差を使う。初回は差分を 0 のままにする。
    if (m_IsMouseReadingAvailable)
    {
        m_Mouse.DeltaX = m_Mouse.State.positionX - previous.positionX;
        m_Mouse.DeltaY = m_Mouse.State.positionY - previous.positionY;
        m_Mouse.WheelX = m_Mouse.State.wheelX - previous.wheelX;
        m_Mouse.WheelY = m_Mouse.State.wheelY - previous.wheelY;
    }
    m_IsMouseReadingAvailable = true;
}

void InputManager::ReadControllers()
{
    for (InputManager::Controller& controller : m_Controllers)
    {
        ControllerInput& input = controller.m_Input;
        input.PreviousGamepad = input.Gamepad;
        // 読み取りに失敗した場合は、前フレームの入力を残さない。
        input.Gamepad = {};
        ComPtr<IGameInputReading> reading;
        input.Kind = controller.m_Device->GetSupportedInput();
        // 標準ゲームパッド形式を取得する。対応しない装置では Gamepad は中立のまま。
        if (SUCCEEDED(m_GameInput->GetCurrentReading(GameInputKindGamepad, controller.m_Device.Get(), reading.GetAddressOf())))
        {
            reading->GetGamepadState(&input.Gamepad);
        }
    }
}

bool InputManager::IsMouseButtonDown(GameInputMouseButtons button) const
{
    return button != GameInputMouseNone && (m_Mouse.State.buttons & button) == button;
}

bool InputManager::IsMouseButtonPressed(GameInputMouseButtons button) const
{
    return IsMouseButtonDown(button) && (m_PreviousMouseButtons & button) != button;
}

bool InputManager::IsMouseButtonReleased(GameInputMouseButtons button) const
{
    return button != GameInputMouseNone && !IsMouseButtonDown(button) && (m_PreviousMouseButtons & button) == button;
}
