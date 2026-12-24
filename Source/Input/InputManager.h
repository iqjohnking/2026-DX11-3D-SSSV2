#pragma once

#include <Windows.h>
#include <GameInput.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#if defined(_DEBUG)
#include <string>
#endif
#include <vector>

// GameInput の型は入力 API の境界だけで使用する。
namespace InputAPI = GameInput::v4;

/// 接続中の一台分の入力状態。装置の操作用インターフェイスは保持しない。
struct ControllerInput
{
    InputAPI::GameInputKind Kind = InputAPI::GameInputKindUnknown;
    // 標準ゲームパッドの A/B/X/Y、スティック、トリガーを名前付きで扱う。
    InputAPI::GameInputGamepadState Gamepad{};
    // ボタンとトリガーの変化を同じ前フレームの状態で比較する。
    InputAPI::GameInputGamepadState PreviousGamepad{};
};

/// マウスの読み取り値と、前回の有効な読み取りからの差分。
struct MouseInput
{
    // GameInput の状態には移動とホイールの累積値が含まれる。
    InputAPI::GameInputMouseState State{};
    // 以下は前回の有効な読み取りとの差分。初回と入力復帰直後は 0。
    std::int64_t DeltaX = 0;
    std::int64_t DeltaY = 0;
    std::int64_t WheelX = 0;
    std::int64_t WheelY = 0;
};

/// キーボード、マウス、接続中の各コントローラーをフレーム単位で読み取る。
class InputManager final
{
public:
    /// 一台分の装置と入力状態をまとめ、ゲーム側には読み取り専用の状態だけを公開する。
    class Controller final
    {
    public:
        const ControllerInput& GetInput() const { return m_Input; }
#if defined(_DEBUG)
        const std::string& GetDisplayName() const { return m_DisplayName; }
        std::uint16_t GetVendorId() const { return m_VendorId; }
        std::uint16_t GetProductId() const { return m_ProductId; }
#endif

    private:
        friend class InputManager;
        Microsoft::WRL::ComPtr<InputAPI::IGameInputDevice> m_Device;
        ControllerInput m_Input;
        // 最後に装置へ送った振動。
        InputAPI::GameInputRumbleParams m_Vibration{};
#if defined(_DEBUG)
        std::string m_DisplayName;
        std::uint16_t m_VendorId = 0;
        std::uint16_t m_ProductId = 0;
#endif
    };

    static std::shared_ptr<InputManager> GetInstance();
    ~InputManager();
    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;

    HRESULT Initialize();
    /// Game がフレームの先頭で一度呼ぶ。その後、場面やオブジェクトが同じ状態を参照する。
    void Update();
    /// Application がフォーカス変更や終了確認時に呼び、入力受付を切り替える。
    void SetActive(bool isActive);
    bool IsActive() const { return m_IsActive; }
    /// 同じフレーム内で失焦・復帰した場合も、操作側の比較基準を更新する。
    bool IsTransitionResetThisFrame() const { return m_IsTransitionResetThisFrame; }
    /// 操作に使う先頭の標準ゲームパッドだけを 0～1 の強さで振動させる。変わった時だけ装置へ送り、入力停止中は鳴らさない。
    void SetVibration(float lowFrequency, float highFrequency);
    void Shutdown();

    /// Windows 仮想キーが現在押されていれば true。
    bool IsKeyDown(std::uint8_t virtualKey) const { return m_Keys[virtualKey]; }
    /// Windows 仮想キーが前回は離されていて、今回は押されていれば true。
    bool IsKeyPressed(std::uint8_t virtualKey) const { return m_Keys[virtualKey] && !m_PreviousKeys[virtualKey]; }
    /// Windows 仮想キーが前回は押されていて、今回は離されていれば true。
    bool IsKeyReleased(std::uint8_t virtualKey) const { return !m_Keys[virtualKey] && m_PreviousKeys[virtualKey]; }
    bool IsMouseButtonDown(InputAPI::GameInputMouseButtons button) const;
    bool IsMouseButtonPressed(InputAPI::GameInputMouseButtons button) const;
    bool IsMouseButtonReleased(InputAPI::GameInputMouseButtons button) const;
    const MouseInput& GetMouse() const { return m_Mouse; }
    /// 要素への参照や添字は次の Update で無効になる場合があるため、毎フレーム取得する。
    const std::vector<Controller>& GetControllers() const { return m_Controllers; }

private:
    InputManager() = default;
    // GameInput の装置通知から Update へ渡す、接続・切断の記録。
    struct DeviceChange
    {
        Microsoft::WRL::ComPtr<InputAPI::IGameInputDevice> Device;
        bool IsConnected;
    };
    static void CALLBACK DeviceChanged(
        InputAPI::GameInputCallbackToken token,
        void* context,
        InputAPI::GameInputDeviceEvent deviceEvent,
        InputAPI::IGameInputDevice* device);
    void ApplyDeviceChanges();
    void ReadKeyboard();
    void ReadMouse();
    void ReadControllers();

    // ComPtr は GameInput インターフェイスの参照カウントを管理する。
    // GetInstance の shared_ptr は InputManager 自体を管理するため、用途が異なる。
    Microsoft::WRL::ComPtr<InputAPI::IGameInput> m_GameInput;
    Microsoft::WRL::ComPtr<InputAPI::IGameInputDevice> m_KeyboardDevice;
    Microsoft::WRL::ComPtr<InputAPI::IGameInputDevice> m_MouseDevice;
    APP_LOCAL_DEVICE_ID m_KeyboardId{};
    APP_LOCAL_DEVICE_ID m_MouseId{};
    InputAPI::GameInputCallbackToken m_DeviceCallback = 0;
    // 通知側と Update 側が同時に触れるのは、この装置変更キューだけ。
    std::mutex m_DeviceMutex;
    std::vector<DeviceChange> m_DeviceChanges;
    // 装置と状態を一緒に追加・削除し、別配列の添字対応を必要としない。
    std::vector<Controller> m_Controllers;
    std::array<bool, 256> m_Keys{};
    std::array<bool, 256> m_PreviousKeys{};
    MouseInput m_Mouse{};
    InputAPI::GameInputMouseButtons m_PreviousMouseButtons = InputAPI::GameInputMouseNone;
    bool m_IsActive = false;
    // 復帰後の最初の読み取りを比較の基準にし、Pressed/Released を発生させない。
    bool m_IsTransitionResetPending = true;
    bool m_IsTransitionResetThisFrame = true;
    // 有効な前回値がないと、累積値から正しいマウス差分を計算できない。
    bool m_IsMouseReadingAvailable = false;
};
