#pragma once

#include <SimpleMath.h>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Input/ControlBindings.h"

class InputManager;

/// 右側の 4 ボタンは名前ではなく位置で表す。GameInput の A・B・X・Y はそれぞれ下・右・左・上。
enum class GamepadControl
{
    FaceDown, FaceRight, FaceLeft, FaceUp, L, R, ZL, ZR, Plus, LeftStick, RightStick, DpadVertical, DpadHorizontal, DpadAllDirections, Count
};

/// 操作提示に使うキーボード・マウスの画像。
enum class KeyboardMouseControl
{
    Enter, Escape, ArrowUp, ArrowDown, ArrowLeft, ArrowRight, ArrowKeys, Wasd, Q, E, R, T, H, Space, Shift, MouseLeft, MouseRight, MouseMove, Count
};

/// 文中の !input(名前) に出す画像。装置ごとに最大 2 枚、0 枚は割り当てなし。
struct InputHint
{
    std::array<KeyboardMouseControl, 2> KeyboardMouse{};
    std::size_t KeyboardMouseCount = 0;
    std::array<GamepadControl, 2> Gamepad{};
    std::size_t GamepadCount = 0;
};

/// キー名ではなく、ゲーム内の操作を表す。
enum class InputAction : int
{
#if defined(_DEBUG)
    ToggleEditorMode,
    EditorSelect,
    EditorScale,
    EditorRotate,
    EditorMove,
    EditorTogglePickTarget,
    EditorFast,
    EditorToggleSimulation,
    EditorStepFrame,
    TogglePerformance,
    ToggleGizmos,
    NextScene,
    DebugPlayerDeath,
#endif
    // カメラ操作。写真モードと開発用カメラでも使う。
    CameraLookDrag,
    CameraMove,
    CameraLook,
    CameraLookDelta,
    MouseLookDelta,
    // プレイヤー操作。Move から ItemSlotRight までを同じ入力先として扱う。
    Move,
    Walk,
    Dash,
    Jump,
    PodFireToggle,
    // 2D 子機の位置と照準。IJKL または右スティック。
    PodAim,
    Interact,
    LightAttack,
    HeavyAttack,
    Guard,
    LockOn,
    // 通常の視点キーを、3D ロック中だけ対象切替として使う。
    LockTargetLookPrevious,
    LockTargetLookNext,
    LockTargetLookUp,
    LockTargetLookDown,
    PodProgram,
    CameraReset,
    SelfDestruct,
    // ゲームパッドの組み合わせで先に押すボタン。単独では何も起こさない。
    GamepadCombo,
    // 実装前の機能も入力先だけを予約する。
    UseItem,
    ToggleLight,
    ItemSlotLeft,
    ItemSlotRight,
    // ポーズはプレイヤー操作とメニューの両方で使う。
    Pause,
    // メニュー操作。Quit から MenuToggleHud までを同じ入力先として扱う。
    Quit,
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
    // 演出の長押しスキップ。決定と同じ割り当て。
    CutsceneSkip,
    MenuToggleHud,
    Count
};

/// 一つのボタンの今回と前回の押下。InputActions の内部計算で使う。
struct InputButtonSample
{
    bool IsDown = false;
    bool IsPrevious = false;
};

/// ハードウェア入力をゲーム内の操作へ変換し、フレーム内で共通の操作状態を提供する。
class InputActions final
{
public:
    enum class InputMode { Player, Menu, CameraOnly };
    static std::shared_ptr<InputActions> GetInstance();
    InputActions(const InputActions&) = delete;
    InputActions& operator=(const InputActions&) = delete;

    /// Game が InputManager::Update の直後に一度呼ぶ。
    /// 開発版ではツールが使う入力を除外する。ゲームパッドは占有しない。
    /// realDeltaTime は実時間。右スティックの戻り入力の除去に使い、スローの影響を受けない。
    void Update(const InputManager& input, float realDeltaTime, bool isKeyboardCaptured = false, bool isMouseCaptured = false);
    void Shutdown();
    /// 生の入力履歴を保持したまま、利用できる操作先を切り替える。
    void SetInputMode(InputMode mode) { m_InputMode = mode; }
#if defined(_DEBUG)
    /// ゲームと開発ツールの入力を振り分けるため、現在の入力モードを返す。
    InputMode GetInputMode() const { return m_InputMode; }
#endif
    /// 割り当てられたボタンのいずれかが現在押されていれば true。
    bool IsDown(InputAction action) const;
    /// 割り当てをまとめた押下状態が、この更新で離された状態から押された状態になれば true。
    bool IsPressed(InputAction action) const;
    /// 割り当てをまとめた押下状態が、この更新で押された状態から離された状態になれば true。
    bool IsReleased(InputAction action) const;
    /// ロック対象の切替キーを押した時か、右スティックがデッドゾーンを越えた時に画面上の単位方向を返す。
    std::optional<DirectX::SimpleMath::Vector2> GetLockTargetSwitchDirection(float stickDeadZone) const;
    /// ロック対象を順に切り替えるホイールの向き。手前（下）へ回すと 1、奥（上）へ回すと -1、回していなければ 0。
    int GetLockTargetWheelStep() const;
    /// プレイヤーの割り当てを使う。以後の Update から反映する。
    void SetBindings(const ControlBindingsData& bindings);
    const ControlBindingsData& GetBindings() const { return m_Bindings; }
    /// この更新で新しく押された、割り当てられる入力。入力モードに関係なく返す。なければ nullopt。
    std::optional<std::uint32_t> GetPressedBindingInput(BindingDevice device) const
    {
        return m_PressedBindingInputs[static_cast<std::size_t>(device)];
    }
    /// 提示名から画像を求める。未知の名前は nullopt。名前は menuConfirm などの操作名と、方向・カメラの組み合わせ名。
    static std::optional<InputHint> GetInputHint(std::string_view name);
    /// 最後に有効な入力があった装置がゲームパッドなら true。同時に入力された場合はゲームパッドを優先する。
    bool IsGamepadLastUsed() const { return m_IsGamepadLastUsed; }
    /// CameraMove は右・上・前、CameraLook は右・上の方向量。
    /// Move も右・上・前で、水平移動だけを返す。
    /// CameraLookDelta は自由カメラのドラッグ差分、MouseLookDelta は通常の視点差分。
    /// CameraLook は IJKL とスティックの方向量。マウス差分には deltaTime を掛けない。
    DirectX::SimpleMath::Vector3 GetValue(InputAction action, bool isGamepadIncluded = true) const;

private:
    InputActions() { SetBindings(m_Bindings); }
    bool IsActionAvailable(InputAction action) const;
    // スティックを大きく倒した方向と、逆向き入力を捨てる残り秒数。スティックごとに持つ。
    struct StickSnapback
    {
        DirectX::SimpleMath::Vector2 Direction{};
        float Seconds = 0.0f;
    };
    static DirectX::SimpleMath::Vector2 FilterStickSnapback(StickSnapback& snapback, const DirectX::SimpleMath::Vector2& stick, float realDeltaTime);
    struct ActionState
    {
        DirectX::SimpleMath::Vector3 Value{};
        DirectX::SimpleMath::Vector3 GamepadValue{};
        bool IsButton = false;
        bool IsDown = false;
        bool IsPressed = false;
        bool IsReleased = false;
    };
    // キーボード・マウスとゲームパッドの取得結果を合わせ、前フレームとの差から Pressed／Released を求める。
    void SetButton(InputAction action, InputButtonSample keyboardMouse, InputButtonSample gamepad = {});
    // Update の手順の間で受け渡す値。定義は .cpp に置く。
    struct KeyboardMouseButtons;
    struct GamepadFrame;
    using PadActionSamples = std::array<InputButtonSample, static_cast<std::size_t>(InputAction::Count)>;
    // Update の手順（呼び出し順）
    static KeyboardMouseButtons ReadKeyboardMouseButtons(const InputManager& input, bool isMouseCaptured);
#if defined(_DEBUG)
    void SetDebugShortcuts(const InputManager& input, bool isKeyboardCaptured, const KeyboardMouseButtons& keyboardMouse);
#endif
    void SetKeyboardMouseAxes(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured,
        const KeyboardMouseButtons& keyboardMouse);
    GamepadFrame ReadGamepad(const InputManager& input, float realDeltaTime);
    PadActionSamples ReadGamepadButtons(const GamepadFrame& gamepad);
    void SetActionButtons(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured,
        const GamepadFrame& gamepad, const PadActionSamples& padActions);
    void UpdateLastUsedDevice(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured,
        const KeyboardMouseButtons& keyboardMouse, const GamepadFrame& gamepad);
    void UpdatePressedBindingInputs(const InputManager& input, bool isKeyboardCaptured, bool isMouseCaptured, const GamepadFrame& gamepad);
    // Button を Modifier と同時に押すと Action になる。Modifier が 0 なら単独。
    // 通常は Modifier を先に押す。IsAnyOrder ならどちらが先でもよい。
    struct GamepadBinding
    {
        InputAction Action;
        std::uint32_t Button;
        std::uint32_t Modifier;
        bool IsAnyOrder = false;
    };
    ControlBindingsData m_Bindings = ControlBindings::GetDefaults();
    // 固定の割り当てと m_Bindings から作る。組み合わせを先に並べる。
    std::vector<GamepadBinding> m_GamepadBindings;
    std::array<std::optional<std::uint32_t>, static_cast<std::size_t>(BindingDevice::Count)> m_PressedBindingInputs{};
    std::array<ActionState, static_cast<std::size_t>(InputAction::Count)> m_States{};
    // Update の開始時点の状態。SetButton が押下の変化を求めるために使う。
    std::array<ActionState, static_cast<std::size_t>(InputAction::Count)> m_PreviousStates{};
    // 装置の切断などで前回値が信頼できないフレーム。前フレームの Down を使わない。
    bool m_IsTransitionResetPending = false;
    InputMode m_InputMode = InputMode::Player;
    bool m_IsGamepadAvailable = false;
    int m_WheelStep = 0;
    bool m_IsGamepadLastUsed = true;
    DirectX::SimpleMath::Vector2 m_RightStick{};
    DirectX::SimpleMath::Vector2 m_PreviousRightStick{};
    StickSnapback m_LeftStickSnapback;
    StickSnapback m_RightStickSnapback;
    // 組み合わせで使ったボタンは、離すまで通常操作に戻さない。
    std::uint32_t m_ConsumedGamepadButtons = 0;
    std::array<bool, static_cast<std::size_t>(InputAction::Count)> m_ActiveGamepadCombos{};
};
