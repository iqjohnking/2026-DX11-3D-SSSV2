#pragma once

#include <SimpleMath.h>
#include <array>
#include <memory>

class InputManager;

// キー名ではなく、ゲーム内の操作を表す。
enum class InputAction
{
#if defined(_DEBUG)
    ToggleCameraMode,
    TogglePerformance,
    CycleDebugView,
    NextScene,
#endif
    CameraMove,
    CameraLook,
    CameraLookDelta,
    // 以下はプレイヤー操作。実際の行動・状態は利用側が決める。
    Move,
    Walk,
    Dash,
    Jump,
    PodFireToggle,
    PodRelease,
    Interact,
    LightAttack,
    HeavyAttack,
    LockOn,
    LockTargetPrevious,
    LockTargetNext,
    PodProgram,
    CameraReset,
    MouseLookDelta,
    SelfDestruct,
    Pause,
    MenuUp,
    MenuDown,
    MenuLeft,
    MenuRight,
    MenuConfirm,
    MenuBack,
    MenuPreviousPage,
    MenuNextPage,
    MenuResetItem,
    MenuResetPage,
    MenuToggleHud,
    // 低優先度の機能用に入力だけを用意する。
    UseItem,
    ToggleLight,
    Count
};

// ハードウェア状態を操作信号へ変換し、同じフレームの全利用側に公開する。
class InputActions final
{
public:
    static std::shared_ptr<InputActions> GetInstance();
    InputActions(const InputActions&) = delete;
    InputActions& operator=(const InputActions&) = delete;

    // Game が InputManager::Update の直後に一度呼ぶ。
    // 開発版ではツールが使う入力を除外する。ゲームパッドは占有しない。
    void Update(const InputManager& input, bool captureKeyboard = false, bool captureMouse = false);
    void Shutdown();
    // ボタン操作の押下状態。別名キーを合算してから変化を判定する。
    // 長押し時間、切替状態、連段、二段ジャンプは利用側で管理する。
    bool IsDown(InputAction action) const;
    bool IsPressed(InputAction action) const;
    bool IsReleased(InputAction action) const;
    // CameraMove は右・上・前、CameraLook は右・上の方向量。
    // Move も右・上・前で、水平移動だけを返す。
    // CameraLookDelta は自由相機のドラッグ差分、MouseLookDelta は通常の視点差分。
    // CameraLook は IJKL とスティックの方向量。マウス差分には deltaTime を掛けない。
    DirectX::SimpleMath::Vector3 GetValue(InputAction action, bool includeGamepad = true) const;

private:
    InputActions() = default;
    struct ActionState
    {
        DirectX::SimpleMath::Vector3 Value{};
        DirectX::SimpleMath::Vector3 GamepadValue{};
        bool IsButton = false;
        bool Down = false;
        bool Pressed = false;
        bool Released = false;
    };
    std::array<ActionState, static_cast<std::size_t>(InputAction::Count)> m_States{};
};
