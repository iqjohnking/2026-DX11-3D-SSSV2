#pragma once

#include <memory>
#include <optional>
#include "Camera/Camera.h"
#include "Camera/AreaCameraSettings.h"
#include "Camera/SpringArm.h"
#include "Camera/CameraPreferences.h"

class InputActions;
class ObjectManager;
class PlayableCharacterBase;

/// カメラ Manager が所有する第三者視点。追従対象は弱参照で観察する。
class GameplayCameraController final
{
public:
    GameplayCameraController(
        const ObjectManager& objects,
        std::weak_ptr<PlayableCharacterBase> target);
    void ResetFromCamera(const Camera& camera);
    void Update(Camera& camera, float deltaTime);
    // 検証に失敗した場合は、設定と補間状態を変更しない。
    static bool IsValidAreaCameraSettings(const AreaCameraSettings& settings);
    /// 検証に失敗した場合は、設定と補間状態を変更しない。
    bool ApplyAreaCameraSettings(const AreaCameraSettings& settings);
    AreaCameraSettings GetAreaCameraSettings() const;
    /// 運鏡で一時的に変えた FOV も、区域の設定値として引き継がせないため遷移中に含める。
    bool IsFieldOfViewTransitionActive() const { return m_IsFovTransition || m_ShotFieldOfViewRadians != 0.0f; }

    void SetCameraPreferences(const CameraPreferences& preferences) { m_Preferences = preferences; }
    void SetAutoTurnSettings(const CameraAutoTurnSettings& settings) { m_AutoTurn = settings; }
    /// CameraManager が毎フレーム Update の前に渡す、重みを掛け終えた運鏡の量。
    void SetShotOffset(const CameraShotOffset& offset) { m_ShotOffset = offset; }
    const GameplayCameraControllerSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const GameplayCameraControllerSettings& settings);
    float GetYaw() const { return m_Yaw; }
    float GetPitch() const { return m_Pitch; }
    /// 次の Update で、水平角 yaw・俯角 pitch（設定の範囲に収める）で主役を見る位置へ、補間せずに置く（演出の終わり用）。
    /// 壁の回避は通常どおり Arm が行う。角度固定の区域では区域の向き、視角を回せない区域では今の角度に置く。
    void SnapToAngles(float yaw, float pitch);
    /// seconds（実時間）かけて、水平角 yaw・俯角 pitch（設定の範囲に収める）へ回す。その間は視線の入力を受けない。
    /// 視角を回せない区域では何もしない。ロックオン中はロックの構図が優先し、途中で打ち切る。
    void TurnToAngles(float yaw, float pitch, float seconds);
    /// CameraManager が毎フレーム Update の前に渡す。false の間は、プレイヤーの視線の入力と自動旋回で角度を変えない。
    void SetLookEnabled(bool isEnabled) { m_IsLookEnabled = isEnabled; }

private:
    // ===== 細部 =====

    // 今の角度から、水平角 yaw・俯角 pitch への補間を始める。
    void StartTurn(float yaw, float pitch, float seconds);

    // 1 フレームの間だけ使う値。定義は .cpp に置く。
    struct FrameInputs;
    struct ResetFlags;
    struct FramingResult;
    struct ArmResult;

    // Update の手順（呼び出し順）
    FrameInputs BeginFrame(const PlayableCharacterBase& player);
    ResetFlags PrepareReset(const PlayableCharacterBase& player, const InputActions& input, const FrameInputs& frame);
    bool UpdateAngles(const PlayableCharacterBase& player, const InputActions& input,
        const FrameInputs& frame, const ResetFlags& reset, float deltaTime);
    // プレイヤーが視点を動かしたとみなすか。
    bool UpdateLookOperated(const InputActions& input, const DirectX::SimpleMath::Vector3& mouse, float deltaTime);
    void UpdateAutoTurn(const PlayableCharacterBase& player, const InputActions& input,
        const FrameInputs& frame, bool isLookOperated, float deltaTime);
    DirectX::SimpleMath::Vector2 UpdateMouseTurn(const DirectX::SimpleMath::Vector2& turn, bool hasMouseInput, float deltaTime);
    void ResetMouseTurn();
    void UpdateLookAhead(const InputActions& input, float deltaTime);
    FramingResult UpdateLockFraming(const PlayableCharacterBase& player, const FrameInputs& frame, float deltaTime);
    ArmResult UpdateArm(const PlayableCharacterBase& player, const FrameInputs& frame,
        const ResetFlags& reset, const FramingResult& framingResult, bool isMouseTurnApplied, float deltaTime);
    DirectX::SimpleMath::Vector3 UpdateLockLook(const Camera& camera, const PlayableCharacterBase& player,
        const FrameInputs& frame, const FramingResult& framingResult, const ArmResult& arm, float deltaTime);
    void UpdateFieldOfView(Camera& camera, const FrameInputs& frame, const ResetFlags& reset, float deltaTime);

    const ObjectManager& m_Objects;
    std::weak_ptr<PlayableCharacterBase> m_Target;
    GameplayCameraControllerSettings m_Settings{};
    CameraPreferences m_Preferences{};
    CameraAutoTurnSettings m_AutoTurn{};
    // 自動旋回を再開するまでの残り秒数。
    float m_AutoTurnWaitSeconds = 0.0f;
    // マウスで続けて回した角度（ラジアン）と、マウスが止まってからの秒数。
    DirectX::SimpleMath::Vector2 m_ManualMouseTurn{};
    float m_ManualMouseRestSeconds = 0.0f;
    // 前フレームの主役の位置。実際の移動量を求める。
    std::optional<DirectX::SimpleMath::Vector3> m_PreviousPlayerPosition;
    CameraShotOffset m_ShotOffset{};
    SpringArm m_Arm{};
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
    DirectX::SimpleMath::Vector2 m_PendingMouseTurn{};
    float m_MouseTurnElapsedSeconds = 0.0f;
    float m_MouseIdleSeconds = 0.0f;
    bool m_IsResetBehindTarget = true;
    // SnapToAngles の予約。次の Update で Arm を即座に置き、角度は入力で動かさない。
    bool m_IsSnapPending = false;
    bool m_IsLookEnabled = true;
    // ボタンによる回正か TurnToAngles の途中。この間は視線の入力を受けず、開始時の角度から目標の角度へ補間する。
    bool m_IsResetTransition = false;
    float m_ResetElapsedSeconds = 0.0f;
    float m_ResetStartYaw = 0.0f;
    float m_ResetStartPitch = 0.0f;
    // 始めた時に決めた目標（ボタンなら、押した瞬間の主役の背後）。途中では追い直さない。
    float m_ResetTargetYaw = 0.0f;
    float m_ResetTargetPitch = 0.0f;
    float m_ResetSeconds = 0.0f;
    // 解除後も通常の注視方向へ戻り終えるまで補間する。
    bool m_IsLockLookTransition = false;
    // 通常の視線との差。解除中は入力に関係なく 0 へ戻す。
    DirectX::SimpleMath::Vector2 m_LockLookOffset{};
    // Area の通常長との差。解除後は 0 へ戻す。
    float m_LockArmLengthOffset = 0.0f;
    // 区域の切り替え中も滑らかに変わる、視線の上向き角度の現在値。
    float m_ViewPitchOffsetDegrees = 0.0f;
    AreaCameraSettings m_AreaSettings{};
    DirectX::SimpleMath::Vector3 m_LookAheadOffset{};
    bool m_IsFovTransition = false;
    // 前フレームに足した運鏡の量。FOV の基準から差し引く。
    float m_ShotFieldOfViewRadians = 0.0f;
};
