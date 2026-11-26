#pragma once

#include <SimpleMath.h>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class InputManager;

enum class GamepadControl
{
    A, B, X, Y, L, R, ZL, ZR, Plus, LeftStick, RightStick, DpadVertical, DpadHorizontal, DpadAllDirections, Count
};

// 表示用の入力元。表示文字は UI 側の設定ファイルで決め、ここでは割り当てだけを返す。
enum class InputSource { Keys, Space, Shift, MouseLeft, MouseRight, LeftStick, IsRightTriggerPressed };

struct InputBindingSource
{
    InputSource Source = InputSource::Keys;
    // Source が Keys のときの文字キー。移動は前・左・後・右の順に並べる。
    std::wstring Keys;
};

// キー名ではなく、ゲーム内の操作を表す。
enum class InputAction
{
#if defined(_DEBUG)
    ToggleEditorMode,
    EditorSelect,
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
    PodRelease,
    Interact,
    LightAttack,
    HeavyAttack,
    LockOn,
    // 通常の視点キーを、3D ロック中だけ対象切替として使う。
    LockTargetLookPrevious,
    LockTargetLookNext,
    LockTargetLookUp,
    LockTargetLookDown,
    PodProgram,
    CameraReset,
    SelfDestruct,
    // 実装前の機能も入力先だけを予約する。
    UseItem,
    ToggleLight,
    Special1,
    ItemSlotLeft,
    ItemSlotRight,
    // ポーズはプレイヤー操作とメニューの両方で使う。
    Pause,
    // メニュー操作。StartGame から MenuToggleHud までを同じ入力先として扱う。
    StartGame,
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
    MenuToggleHud,
    Count
};

// ハードウェア状態を操作信号へ変換し、同じフレームの全利用側に公開する。
// 一つのボタンの今回と前回の押下。InputActions の内部計算で使う。
struct InputButtonSample
{
    bool IsDown = false;
    bool IsPrevious = false;
};

class InputActions final
{
public:
    enum class InputMode { Player, Menu, CameraOnly };
    static std::shared_ptr<InputActions> GetInstance();
    InputActions(const InputActions&) = delete;
    InputActions& operator=(const InputActions&) = delete;

    // Game が InputManager::Update の直後に一度呼ぶ。
    // 開発版ではツールが使う入力を除外する。ゲームパッドは占有しない。
    // realDeltaTime は実時間。右スティックの戻り入力の除去に使い、スローの影響を受けない。
    void Update(const InputManager& input, float realDeltaTime, bool isKeyboardCaptured = false, bool isMouseCaptured = false);
    void Shutdown();
    // 生の入力履歴を保持したまま、利用できる操作先を切り替える。
    void SetInputMode(InputMode mode) { m_InputMode = mode; }
    // ボタン操作の押下状態。別名キーを合算してから変化を判定する。
    // 長押し時間、切替状態、連段、二段ジャンプは利用側で管理する。
    bool IsDown(InputAction action) const;
    bool IsPressed(InputAction action) const;
    bool IsReleased(InputAction action) const;
    // 3D ロック中の対象切替用。入力があったフレームだけ画面上の単位方向を返す。
    std::optional<DirectX::SimpleMath::Vector2> GetLockTargetSwitchDirection(float stickDeadZone) const;
    // 実際の割り当てから入力元を返す。未接続・ツール占有中の入力は含めない。outSources は毎回作り直す。
    void GetBindingSources(InputAction action, std::vector<InputBindingSource>& outSources) const;
    // 接続状態にかかわらず、操作提示に使うパッドの割り当てを返す。
    static std::optional<GamepadControl> GetGamepadHintControl(InputAction action);
    // CameraMove は右・上・前、CameraLook は右・上の方向量。
    // Move も右・上・前で、水平移動だけを返す。
    // CameraLookDelta は自由カメラのドラッグ差分、MouseLookDelta は通常の視点差分。
    // CameraLook は IJKL とスティックの方向量。マウス差分には deltaTime を掛けない。
    DirectX::SimpleMath::Vector3 GetValue(InputAction action, bool isGamepadIncluded = true) const;

private:
    InputActions() = default;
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
    std::array<ActionState, static_cast<std::size_t>(InputAction::Count)> m_States{};
    // Update の開始時点の状態。SetButton が押下の変化を求めるために使う。
    std::array<ActionState, static_cast<std::size_t>(InputAction::Count)> m_PreviousStates{};
    // 装置の切断などで前回値が信頼できないフレーム。前フレームの Down を使わない。
    bool m_IsTransitionResetPending = false;
    InputMode m_InputMode = InputMode::Player;
    bool m_IsKeyboardAvailable = false;
    bool m_IsMouseAvailable = false;
    bool m_IsGamepadAvailable = false;
    DirectX::SimpleMath::Vector2 m_RightStick{};
    DirectX::SimpleMath::Vector2 m_PreviousRightStick{};
    StickSnapback m_LeftStickSnapback;
    StickSnapback m_RightStickSnapback;
    // 組み合わせで使ったボタンは、離すまで通常操作に戻さない。
    std::uint32_t m_ConsumedGamepadButtons = 0;
    std::array<bool, static_cast<std::size_t>(InputAction::Count)> m_ActiveGamepadCombos{};
};
