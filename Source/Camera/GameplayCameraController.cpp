#include "Camera/GameplayCameraController.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

#include "Input/InputActions.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    float GetFixedYaw(const AreaCameraSettings& settings, const Vector3& playerPosition)
    {
        const float startYaw = DirectX::XMConvertToRadians(settings.YawDegrees);
        if (!settings.PositionYaw) return startYaw;

        const CameraPositionYawSettings& yaw = *settings.PositionYaw;
        Vector3 axis = yaw.End - yaw.Start;
        axis.y = 0.0f;
        const float progress = std::clamp((playerPosition - yaw.Start).Dot(axis) / axis.LengthSquared(), 0.0f, 1.0f);
        // 区間の両端で旋回の変化を緩やかにし、角度は最短側を通る。
        const float eased = progress * progress * (3.0f - 2.0f * progress);
        const float endYaw = DirectX::XMConvertToRadians(yaw.EndYawDegrees);
        return startYaw + std::remainder(endYaw - startYaw, DirectX::XM_2PI) * eased;
    }

    bool IsValidControllerSettings(const GameplayCameraControllerSettings& settings)
    {
        if (!std::isfinite(settings.YawSpeedDegrees) || settings.YawSpeedDegrees < 0.0f ||
            !std::isfinite(settings.PitchSpeedDegrees) || settings.PitchSpeedDegrees < 0.0f ||
            !std::isfinite(settings.MouseRadiansPerPixel) || settings.MouseRadiansPerPixel < 0.0f ||
            !std::isfinite(settings.MouseTurnEaseInSeconds) || settings.MouseTurnEaseInSeconds < 0.0f ||
            settings.MouseTurnEaseInSeconds > 1.0f ||
            !std::isfinite(settings.MinPitchDegrees) || !std::isfinite(settings.MaxPitchDegrees) ||
            settings.MinPitchDegrees <= -89.0f || settings.MaxPitchDegrees >= 89.0f ||
            settings.MinPitchDegrees > settings.MaxPitchDegrees || !std::isfinite(settings.InitialPitchDegrees) ||
            !std::isfinite(settings.ResetSeconds) || settings.ResetSeconds < 0.0f ||
            !std::isfinite(settings.LookAtOffset.x) || !std::isfinite(settings.LookAtOffset.y) ||
            !std::isfinite(settings.LookAtOffset.z) ||
            !std::isfinite(settings.ViewPitchOffsetDegrees) || std::abs(settings.ViewPitchOffsetDegrees) > 45.0f)
        {
            return false;
        }
        return true;
    }

    // 支点から見たカメラの仰角（上から見下ろす側が正）を [minPitch, maxPitch] に収める。
    // 運鏡の位置のずらしで真上を越えて反対側へ回り込んでも、距離と水平方向の向きは保ったまま上限・下限で止める。
    // 止めるのは運鏡で増えた分だけ。SocketOffset や支点の遅れで、ずらす前（basePosition）から範囲外なら、その仰角までは許す。
    Vector3 ClampCameraElevation(const Vector3& position, const Vector3& basePosition, const Vector3& pivot,
        const Vector3& armForward, float minPitch, float maxPitch)
    {
        const Vector3 offset = position - pivot;
        const float length = offset.Length();
        // 支点からカメラへ向かう水平方向。真上・真下を向く Arm では向きが定まらないので触らない。
        Vector3 back(-armForward.x, 0.0f, -armForward.z);
        if (length < 1.0e-4f || back.LengthSquared() < 1.0e-6f) return position;

        back.Normalize();
        const float elevation = std::atan2(offset.y, offset.Dot(back));
        const Vector3 baseOffset = basePosition - pivot;
        const float baseElevation = std::atan2(baseOffset.y, baseOffset.Dot(back));
        const float clamped = std::clamp(elevation, std::min(minPitch, baseElevation), std::max(maxPitch, baseElevation));
        if (clamped == elevation) return position;

        return pivot + (back * std::cos(clamped) + Vector3::Up * std::sin(clamped)) * length;
    }

    // 4.3–4.7 指数平滑化。残りの差に掛ける割合は 1 - exp(-speed * deltaTime)。
    // ここでは速さが 0 以下なら、補間せずそのフレームの目標値を使う。
    float Blend(float speed, float deltaTime)
    {
        if (speed > 0.0f)
        {
            return 1.0f - std::exp(-speed * deltaTime);
        }
        return 1.0f;
    }

    struct LookInput
    {
        Vector3 Look;
        Vector3 Mouse;
    };

    // Area の基準値は書き換えず、プレイヤーの入力倍率を各入力元へ加える。
    LookInput ReadLookInput(const InputActions& input, const CameraPreferences& preferences)
    {
        Vector3 look = input.GetValue(InputAction::CameraLook);
        Vector3 mouse = input.GetValue(InputAction::MouseLookDelta);
        look.x *= preferences.LookSensitivity * (preferences.IsLookXInverted ? -1.0f : 1.0f);
        look.y *= preferences.LookSensitivity * (preferences.IsLookYInverted ? -1.0f : 1.0f);
        mouse.x *= preferences.MouseSensitivity * (preferences.IsMouseXInverted ? -1.0f : 1.0f);
        mouse.y *= preferences.MouseSensitivity * (preferences.IsMouseYInverted ? -1.0f : 1.0f);
        return {look, mouse};
    }
}

// 1 フレームの間だけ使う値。メンバーには残さない。
struct GameplayCameraController::FrameInputs
{
    // 4.7 ロックオンの構図を使える区域か。
    bool CanLockCamera = false;
    // 4.9 ダッシュなどの運鏡。
    CameraShotOffset Shot;
    // ロック中の敵の位置。
    std::optional<Vector3> LockPosition;
    bool IsLocked = false;
    // 前フレームから主役が実際に動いた量。
    Vector3 PlayerMove;
};

struct GameplayCameraController::ResetFlags
{
    // 即座に背後へ戻す。
    bool IsReset = false;
    // 角度を更新する前に取る。回正の最終フレームも Arm の位置遅延を旋回に重ねない。
    bool IsResetRotating = false;
    // SnapToAngles の予約。Arm を補間せずに置く。
    bool IsSnap = false;
};

struct GameplayCameraController::FramingResult
{
    Vector3 TargetPosition;
    Vector3 PlayerLookPosition;
    Vector3 LockLookPosition;
};

struct GameplayCameraController::ArmResult
{
    Vector3 Position;
    Vector3 LookAt;
    // 運鏡の注視点のずらしを足した後の値。
    Vector3 LockLookPosition;
};

// ===== 準備 =====

GameplayCameraController::GameplayCameraController(
    const ObjectManager& objects,
    std::weak_ptr<PlayableCharacterBase> target)
    : m_Objects(objects), m_Target(std::move(target))
{
}

bool GameplayCameraController::ApplyAreaCameraSettings(const AreaCameraSettings& settings)
{
    if (!IsValidAreaCameraSettings(settings)) return false;

    // Arm の検証も終えてから、Controller と実際の Arm をまとめて更新する。
    SpringArm nextArm = m_Arm;
    if (!nextArm.SetSettings(settings.Arm) || !SetSettings(settings.Controller)) return false;

    m_Arm = nextArm;
    m_AreaSettings = settings;
    // 4.1 プロファイル切り替え後は、現在の視野角から新しい設定へ徐々に寄せる。
    m_IsFovTransition = true;
    return true;
}

bool GameplayCameraController::SetSettings(const GameplayCameraControllerSettings& settings)
{
    if (!IsValidControllerSettings(settings)) return false;

    m_Settings = settings;
    m_Pitch = std::clamp(
        m_Pitch,
        DirectX::XMConvertToRadians(settings.MinPitchDegrees),
        DirectX::XMConvertToRadians(settings.MaxPitchDegrees));
    return true;
}

// ===== 開始 =====

void GameplayCameraController::ResetFromCamera(const Camera& camera)
{
    Vector3 forward = camera.GetTarget() - camera.GetPosition();
    if (forward.LengthSquared() > 1.0e-6f)
    {
        forward.Normalize();
        m_Yaw = std::atan2(forward.x, forward.z);
        m_Pitch = std::clamp(
            -std::asin(std::clamp(forward.y, -1.0f, 1.0f)),
            DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
            DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees));
    }
    // 初回・自由カメラから戻る時は、追従対象の背後へ一度だけ配置する。
    m_IsResetBehindTarget = true;
    m_IsResetTransition = false;
    m_IsLockLookTransition = false;
    m_LockLookOffset = Vector2::Zero;
    m_LockArmLengthOffset = 0.0f;
    m_AutoTurnWaitSeconds = 0.0f;
    m_ManualMouseTurn = Vector2::Zero;
    m_ManualMouseRestSeconds = 0.0f;
    m_PreviousPlayerPosition.reset();
    ResetMouseTurn();
    m_Arm.ResetState();
}

void GameplayCameraController::SnapToAngles(float yaw, float pitch)
{
    // 玩家が視角を回せない区域では、演出の向きを残すと戻せなくなるので演出前の角度を保つ。
    if (m_AreaSettings.Mode == AreaCameraMode::Orbit && m_AreaSettings.InputMode == AreaCameraInputMode::Orbit)
    {
        m_Yaw = std::remainder(yaw, DirectX::XM_2PI);
        m_Pitch = std::clamp(pitch, DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
            DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees));
    }
    m_IsSnapPending = true;
    m_IsResetBehindTarget = false;
    m_IsResetTransition = false;
    m_IsLockLookTransition = false;
    m_LockLookOffset = Vector2::Zero;
    m_LockArmLengthOffset = 0.0f;
    ResetMouseTurn();
}

void GameplayCameraController::TurnToAngles(float yaw, float pitch, float seconds)
{
    if (m_AreaSettings.Mode != AreaCameraMode::Orbit || m_AreaSettings.InputMode != AreaCameraInputMode::Orbit) return;

    if (seconds <= 0.0f)
    {
        SnapToAngles(yaw, pitch);
        return;
    }
    m_IsResetBehindTarget = false;
    StartTurn(yaw, std::clamp(pitch, DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
        DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees)), seconds);
}

void GameplayCameraController::StartTurn(float yaw, float pitch, float seconds)
{
    m_IsResetTransition = true;
    m_ResetElapsedSeconds = 0.0f;
    m_ResetSeconds = seconds;
    m_ResetStartYaw = m_Yaw;
    m_ResetStartPitch = m_Pitch;
    m_ResetTargetYaw = yaw;
    m_ResetTargetPitch = pitch;
    m_IsLockLookTransition = false;
    m_LockLookOffset = Vector2::Zero;
}

// ===== 毎フレーム =====

// 手法の用語は機能説明書 04_camera の 4.10 を参照。
// 4.1 ゲームプレイ用・フリー・勝利用コントローラーの切り替えは CameraManager が行う。
// Game がキャラクターの移動と衝突処理を終えた後、CameraManager から実時間で呼ばれる。
// 入力とアームの角度を決め、ロックオンの構図、アーム先端の位置、最終的な視線の順に計算する。
void GameplayCameraController::Update(Camera& camera, float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    // 4.1 追従対象は弱参照で持ち、この更新中だけ共有参照を取得する。
    const std::shared_ptr<PlayableCharacterBase> player = m_Target.lock();
    // 生存していても、追加待ちや世界から外れた対象には追従しない。
    if (!player || !player->IsActive() || m_Objects.FindObject(player->GetId()) != player.get()) return;

    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return;

    // 順序に意味がある。m_Yaw／m_Pitch は角度、ロックオンの構図の順に書き換え、Arm がその値を使う。
    const FrameInputs frame = BeginFrame(*player);
    const ResetFlags reset = PrepareReset(*player, *input, frame);
    const bool isMouseTurnApplied = UpdateAngles(*player, *input, frame, reset, deltaTime);
    UpdateLookAhead(*input, deltaTime);
    const FramingResult framingResult = UpdateLockFraming(*player, frame, deltaTime);
    const ArmResult arm = UpdateArm(*player, frame, reset, framingResult, isMouseTurnApplied, deltaTime);
    const Vector3 lookAt = UpdateLockLook(camera, *player, frame, framingResult, arm, deltaTime);
    // 4.5 このカメラ位置を使い、更新後に CameraManager::UpdateOcclusion が遮蔽物のフェードを処理する。
    // プレイヤーのカプセルの両端と中央への 3 本の線分で判定し、不透明度はフェード時と復帰時で別々の速さを使う。
    // 描画側は Alpha Dither で画素を間引き、遮蔽物の奥が見えるようにする。
    // 4.8 CameraManager::GetRenderCamera は描画用の注視点だけを右・上方向に円を描くようにずらし、振幅を徐々に減らす。
    camera.SetView(arm.Position, lookAt);
    UpdateFieldOfView(camera, frame, reset, deltaTime);
}

// ===== 細部 =====

// ----- Update の手順（呼び出し順） -----

GameplayCameraController::FrameInputs GameplayCameraController::BeginFrame(const PlayableCharacterBase& player)
{
    FrameInputs frame;
    // 4.7 ロックオン時のフレーミングは、自由に 3D 移動できるオービットカメラに適用する。
    frame.CanLockCamera = player.GetMovement().GetAreaMovementSettings().Mode == AreaMovementMode::Free3D &&
        m_AreaSettings.Mode == AreaCameraMode::Orbit && m_AreaSettings.InputMode == AreaCameraInputMode::Orbit;
    if (!frame.CanLockCamera)
    {
        m_IsLockLookTransition = false;
        m_LockLookOffset = Vector2::Zero;
        m_LockArmLengthOffset = 0.0f;
    }
    // 4.9 ダッシュなどのカメラ演出は、ロックオン中を含む 3D のオービットカメラに適用する。
    // 再生は CameraManager の CameraShotPlayer が行い、SmoothStep でフェードした分を SetShotOffset で受け取る。
    frame.Shot = frame.CanLockCamera ? m_ShotOffset : CameraShotOffset{};
    if (frame.CanLockCamera)
    {
        frame.LockPosition = player.GetLockOnTargetPosition();
    }
    frame.IsLocked = frame.LockPosition.has_value();
    const Vector3 playerPosition = player.GetWorldPosition();
    if (m_PreviousPlayerPosition)
    {
        frame.PlayerMove = playerPosition - *m_PreviousPlayerPosition;
    }
    m_PreviousPlayerPosition = playerPosition;
    return frame;
}

// 4.2 カメラリセット。リセット入力によるロック解除は Lucian 側で行い、ここではカメラの向きを戻す。
// 初回、設定時間が 0 の場合、固定角度のエリアでは即座に切り替える。
GameplayCameraController::ResetFlags GameplayCameraController::PrepareReset(
    const PlayableCharacterBase& player, const InputActions& input, const FrameInputs& frame)
{
    ResetFlags reset;
    const bool isResetPressed = !frame.IsLocked && !m_IsResetTransition && input.IsPressed(InputAction::CameraReset);
    const bool isSmoothReset = isResetPressed && !m_IsResetBehindTarget && m_Settings.ResetSeconds > 0.0f &&
        m_AreaSettings.Mode != AreaCameraMode::FixedAngle;
    reset.IsReset = !frame.IsLocked && (m_IsResetBehindTarget || (isResetPressed && !isSmoothReset));
    if (frame.IsLocked)
    {
        m_IsResetBehindTarget = false;
        // ロックオンが視線を決めるので、回正の途中でも打ち切る。
        m_IsResetTransition = false;
    }
    if (isSmoothReset)
    {
        // 押した瞬間の主役の背後で固定する。回正中の移動は向きが旋回中のカメラ基準で変わるため、毎フレーム追うと回り過ぎる。
        StartTurn(player.GetWorldRotation().y + DirectX::XM_PI, DirectX::XMConvertToRadians(std::clamp(
            m_Settings.InitialPitchDegrees,
            m_Settings.MinPitchDegrees,
            m_Settings.MaxPitchDegrees)), m_Settings.ResetSeconds);
    }
    // 回正の角度は曲線で決め済みなので、Arm の位置遅延を旋回に重ねない。
    reset.IsResetRotating = m_IsResetTransition && m_AreaSettings.Mode != AreaCameraMode::FixedAngle;
    if (m_IsSnapPending)
    {
        // 角度固定の区域は区域の向きへ即座に戻す（IsReset がそれを行う）。それ以外は SnapToAngles の角度を使う。
        reset.IsSnap = true;
        reset.IsReset = !frame.IsLocked && m_AreaSettings.Mode == AreaCameraMode::FixedAngle;
        m_IsSnapPending = false;
    }
    return reset;
}

bool GameplayCameraController::UpdateAngles(const PlayableCharacterBase& player, const InputActions& input,
    const FrameInputs& frame, const ResetFlags& reset, float deltaTime)
{
    const bool canOrbit = !frame.IsLocked && m_IsLookEnabled && m_AreaSettings.InputMode == AreaCameraInputMode::Orbit;
    if (!canOrbit || reset.IsReset || m_IsResetTransition || reset.IsSnap)
    {
        ResetMouseTurn();
    }
    // 置く瞬間は SnapToAngles の角度をそのまま使う。
    if (reset.IsSnap && !reset.IsReset) return false;

    if (reset.IsReset)
    {
        m_IsLockLookTransition = false;
        m_LockLookOffset = Vector2::Zero;
        // モデルの前方は -Z。背後から見た視線は役者と同じ向きになる。
        m_Yaw = std::remainder(player.GetWorldRotation().y + DirectX::XM_PI, DirectX::XM_2PI);
        m_Pitch = DirectX::XMConvertToRadians(std::clamp(
            m_Settings.InitialPitchDegrees,
            m_Settings.MinPitchDegrees,
            m_Settings.MaxPitchDegrees));
        m_IsResetBehindTarget = false;
        if (m_AreaSettings.Mode == AreaCameraMode::FixedAngle)
        {
            m_Yaw = GetFixedYaw(m_AreaSettings, player.GetWorldPosition());
            m_Pitch = DirectX::XMConvertToRadians(m_AreaSettings.PitchDegrees);
        }
    }
    else if (m_AreaSettings.Mode == AreaCameraMode::FixedAngle)
    {
        // 4.1 固定角度ではエリア指定の向きに寄せ、位置の追従は SpringArm に任せる。
        const float blend = Blend(m_AreaSettings.AngleSmoothSpeed, deltaTime);
        const float targetYaw = GetFixedYaw(m_AreaSettings, player.GetWorldPosition());
        m_Yaw += std::remainder(targetYaw - m_Yaw, DirectX::XM_2PI) * blend;
        m_Pitch += (DirectX::XMConvertToRadians(m_AreaSettings.PitchDegrees) - m_Pitch) * blend;
    }
    else if (m_IsResetTransition)
    {
        // 回正の間は右スティックもマウスも読まない（視線を操作できない）。
        m_ResetElapsedSeconds += deltaTime;
        const float ratio = std::min(m_ResetElapsedSeconds / m_ResetSeconds, 1.0f);
        // 4.2 押した瞬間から回り始め、終わりだけを緩やかにする（2 次の ease-out）。
        const float eased = 1.0f - (1.0f - ratio) * (1.0f - ratio);
        // 水平角は最短側へ回る。
        m_Yaw = std::remainder(m_ResetStartYaw + std::remainder(m_ResetTargetYaw - m_ResetStartYaw, DirectX::XM_2PI) * eased, DirectX::XM_2PI);
        m_Pitch = m_ResetStartPitch + (m_ResetTargetPitch - m_ResetStartPitch) * eased;
        m_IsResetTransition = ratio < 1.0f;
    }
    else if (canOrbit)
    {
        // 4.1 オービットカメラは、入力で支点を回る角度を変える。
        // 4.2 CameraLook には InputActions が右スティックと IJKL の入力をまとめて渡す。
        const auto [look, mouse] = ReadLookInput(input, m_Preferences);
        UpdateAutoTurn(player, input, frame, UpdateLookOperated(input, mouse, deltaTime), deltaTime);
        // 4.2 スティックとキーの旋回はその場で反映する。
        const float yawSign = m_Settings.IsXInverted ? -1.0f : 1.0f;
        const float pitchSign = m_Settings.IsYInverted ? 1.0f : -1.0f;
        const float yawDelta = look.x * DirectX::XMConvertToRadians(m_Settings.YawSpeedDegrees) * deltaTime;
        const float pitchDelta = look.y * DirectX::XMConvertToRadians(m_Settings.PitchSpeedDegrees) * deltaTime;
        const float minPitch = DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees);
        const float maxPitch = DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees);
        const float inputPitch = m_Pitch + pitchDelta * pitchSign;
        m_Pitch = std::clamp(inputPitch, minPitch, maxPitch);

        const float mouseYaw = mouse.x * m_Settings.MouseRadiansPerPixel * yawSign;
        const float mousePitch = mouse.y * m_Settings.MouseRadiansPerPixel * pitchSign;
        const bool hasMouseInput = mouseYaw != 0.0f || mousePitch != 0.0f;
        const float pendingPitch = m_Pitch + m_PendingMouseTurn.y;
        const float limitedPitch = std::clamp(pendingPitch, minPitch, maxPitch);
        m_PendingMouseTurn.y += limitedPitch - pendingPitch;
        const float requestedPitch = mousePitch + (inputPitch - m_Pitch) + (pendingPitch - limitedPitch);
        const float limitedMousePitch = std::clamp(requestedPitch, minPitch - limitedPitch, maxPitch - limitedPitch);
        const Vector2 mouseTurn{mouseYaw, limitedMousePitch};
        const Vector2 appliedMouseTurn = UpdateMouseTurn(mouseTurn, hasMouseInput, deltaTime);
        m_Yaw = std::remainder(m_Yaw + yawDelta * yawSign + appliedMouseTurn.x, DirectX::XM_2PI);
        m_Pitch = std::clamp(m_Pitch + appliedMouseTurn.y, minPitch, maxPitch);
        return m_Settings.MouseTurnEaseInSeconds > 0.0f && appliedMouseTurn != Vector2::Zero;
    }
    return false;
}

// 触れただけのマウスの動きや、スティックの中央からの小さなずれは、視点の操作に数えない。
bool GameplayCameraController::UpdateLookOperated(const InputActions& input, const Vector3& mouse, float deltaTime)
{
    // 感度の設定で判定が変わらないよう、感度を掛ける前の傾きを見る。
    const bool isStickOperated = input.GetValue(InputAction::CameraLook).Length() >= m_AutoTurn.ManualStickAmount;
    const Vector2 mouseTurn = Vector2(mouse.x, mouse.y) * m_Settings.MouseRadiansPerPixel;
    if (mouseTurn == Vector2::Zero)
    {
        // ゆっくり動かすと入力のないフレームが挟まるので、少し止まるまでは続きとして数える。
        constexpr float kMouseRestSeconds = 0.2f;
        m_ManualMouseRestSeconds += deltaTime;
        if (m_ManualMouseRestSeconds >= kMouseRestSeconds)
        {
            m_ManualMouseTurn = Vector2::Zero;
        }
        return isStickOperated;
    }
    m_ManualMouseRestSeconds = 0.0f;
    m_ManualMouseTurn += mouseTurn;
    return isStickOperated || m_ManualMouseTurn.Length() >= DirectX::XMConvertToRadians(m_AutoTurn.ManualMouseDegrees);
}

// 移動中に、水平角を進行方向の後ろへ回す。視点の操作を優先し、操作した直後はその向きを保つ。
void GameplayCameraController::UpdateAutoTurn(const PlayableCharacterBase& player, const InputActions& input,
    const FrameInputs& frame, bool isLookOperated, float deltaTime)
{
    if (isLookOperated)
    {
        m_AutoTurnWaitSeconds = m_AutoTurn.ResumeDelaySeconds;
        return;
    }
    m_AutoTurnWaitSeconds = std::max(m_AutoTurnWaitSeconds - deltaTime, 0.0f);
    if (m_AutoTurnWaitSeconds > 0.0f || !frame.CanLockCamera || !player.IsAlive() || !player.IsInputEnabled() ||
        input.GetValue(InputAction::Move).LengthSquared() <= 1.0e-6f)
    {
        return;
    }

    // 入力の向きではなく実際の移動量を使う。壁に押し当てている間やヒットストップ中は回さない。
    const Vector3& move = frame.PlayerMove;
    constexpr float kMinMoveSpeed = 0.1f; // m/秒。これ以下は止まっているとみなす。
    const float minDistance = kMinMoveSpeed * deltaTime;
    if (move.x * move.x + move.z * move.z <= minDistance * minDistance) return;

    // 真横への移動で最も速く、進行方向の後ろへ近づくほど遅くなる。カメラへ向かう移動では 0 になり、急に反転しない。
    // 1 フレームに回す量は時間だけに比例させ、フレームレートで速さが変わらないようにする。
    const float moveAngle = std::atan2(move.x, move.z) - m_Yaw;
    const float yawSpeed = DirectX::XMConvertToRadians(m_AutoTurn.YawSpeedDegrees) * m_Preferences.AutoTurnSpeed;
    m_Yaw = std::remainder(m_Yaw + std::sin(moveAngle) * yawSpeed * deltaTime, DirectX::XM_2PI);
}

Vector2 GameplayCameraController::UpdateMouseTurn(const Vector2& turn, bool hasMouseInput, float deltaTime)
{
    const float easeInSeconds = m_Settings.MouseTurnEaseInSeconds;
    if (easeInSeconds <= 0.0f)
    {
        const Vector2 appliedTurn = m_PendingMouseTurn + turn;
        ResetMouseTurn();
        return appliedTurn;
    }
    if (hasMouseInput)
    {
        // 動き始めだけ増速し、時間を過ぎたらそのフレームの入力をそのまま通す。
        m_MouseTurnElapsedSeconds = std::min(m_MouseTurnElapsedSeconds + deltaTime, easeInSeconds);
        m_MouseIdleSeconds = 0.0f;
        const Vector2 appliedTurn = turn * (m_MouseTurnElapsedSeconds / easeInSeconds);
        m_PendingMouseTurn += turn - appliedTurn;
        return appliedTurn;
    }

    // 入力が止まったら、立ち上がりで保留した角度を短く減速しながら使い切る。
    const Vector2 pendingTurn = m_PendingMouseTurn + turn;
    const float remainingSeconds = easeInSeconds - m_MouseIdleSeconds;
    if (remainingSeconds <= deltaTime)
    {
        ResetMouseTurn();
        return pendingTurn;
    }
    m_MouseIdleSeconds += deltaTime;
    const float remainingRatio = (remainingSeconds - deltaTime) / remainingSeconds;
    m_PendingMouseTurn = pendingTurn * (remainingRatio * remainingRatio);
    return pendingTurn - m_PendingMouseTurn;
}

void GameplayCameraController::ResetMouseTurn()
{
    m_PendingMouseTurn = Vector2::Zero;
    m_MouseTurnElapsedSeconds = 0.0f;
    m_MouseIdleSeconds = 0.0f;
}

void GameplayCameraController::UpdateLookAhead(const InputActions& input, float deltaTime)
{
    Vector3 desiredLookAhead = Vector3::Zero;
    if (m_AreaSettings.InputMode == AreaCameraInputMode::LookAhead && !m_IsResetTransition)
    {
        const auto [look, mouse] = ReadLookInput(input, m_Preferences);
        // 4.6 LookAhead は注視点の目標オフセットを指定する。角速度と違い、スティックの傾きには経過時間を掛けない。
        // マウスの値は 1 フレームに動いた量なので、基準の長さのフレームで動く量へ直し、同じ速さなら同じオフセットにする。
        constexpr float kMouseReferenceSeconds = 1.0f / 60.0f;
        const float mouseScale = (deltaTime > 0.0f) ? m_Settings.MouseRadiansPerPixel * kMouseReferenceSeconds / deltaTime : 0.0f;
        const float horizontal = std::clamp(look.x + mouse.x * mouseScale, -1.0f, 1.0f) *
            ((m_Settings.IsXInverted) ? -1.0f : 1.0f);
        const float vertical = std::clamp(look.y + mouse.y * mouseScale, -1.0f, 1.0f) *
            ((m_Settings.IsYInverted) ? -1.0f : 1.0f);
        // 4.6 WorldXZ はワールド座標の XZ 平面、CameraLocal はカメラの右・上方向へずらす。
        if (m_AreaSettings.LookAheadSpace == AreaLookAheadSpace::WorldXZ)
        {
            desiredLookAhead = {horizontal * m_AreaSettings.LookAheadMaxOffset.x, 0.0f,
                vertical * m_AreaSettings.LookAheadMaxOffset.y};
        }
        else
        {
            const Vector3 right{std::cos(m_Yaw), 0.0f, -std::sin(m_Yaw)};
            const Vector3 forward{std::sin(m_Yaw) * std::cos(m_Pitch), -std::sin(m_Pitch),
                std::cos(m_Yaw) * std::cos(m_Pitch)};
            desiredLookAhead = right * (horizontal * m_AreaSettings.LookAheadMaxOffset.x) +
                forward.Cross(right) * (vertical * m_AreaSettings.LookAheadMaxOffset.y);
        }
    }
    // 注視点のオフセットを指数平滑化し、入力を離したときは徐々に中央へ戻す。
    m_LookAheadOffset = Vector3::Lerp(m_LookAheadOffset, desiredLookAhead,
        Blend(m_AreaSettings.LookAheadSmoothSpeed, deltaTime));
}

GameplayCameraController::FramingResult GameplayCameraController::UpdateLockFraming(
    const PlayableCharacterBase& player, const FrameInputs& frame, float deltaTime)
{
    const Vector3 targetPosition = player.GetWorldPosition() + m_LookAheadOffset + player.GetCameraPivotOffset();
    const CameraLockFramingSettings& framing = player.GetCameraLockFramingSettings();
    const Vector3 playerLookPosition = targetPosition + m_Settings.LookAtOffset;
    Vector3 lockLookPosition = playerLookPosition;
    float desiredLengthOffset = 0.0f;
    if (frame.IsLocked)
    {
        const Vector3 toEnemy = *frame.LockPosition - playerLookPosition;
        const float distance = toEnemy.Length();
        // 4.7 近距離では二人の中点を見て、距離が開くにつれて SmoothStep で敵へ注視点を寄せる。
        const float range = framing.FarLookDistance - framing.NearLookDistance;
        float distanceBlend = (range > 0.0f) ?
            std::clamp((distance - framing.NearLookDistance) / range, 0.0f, 1.0f) : 1.0f;
        distanceBlend = distanceBlend * distanceBlend * (3.0f - 2.0f * distanceBlend);
        lockLookPosition = Vector3::Lerp(playerLookPosition, *frame.LockPosition, 0.5f + 0.5f * distanceBlend);
        if (toEnemy.x * toEnemy.x + toEnemy.z * toEnemy.z > 1.0e-6f)
        {
            // 4.7 主役から敵への向きを目標に、角度の境界をまたぐときも最短方向に回る。
            const float desiredYaw = std::atan2(toEnemy.x, toEnemy.z);
            const float yawError = std::remainder(desiredYaw - m_Yaw, DirectX::XM_2PI);
            const float absYawError = std::abs(yawError);
            const float boostStart = DirectX::XMConvertToRadians(framing.ArmYawBoostStartDegrees);
            float yawRate = framing.ArmYawSpeed;
            // 敵を追い越したときなどは、しきい値から 180 度まで SmoothStep で旋回加速を強める。
            // 上限は基礎レートに設定値を足した値。通常の小さな角度差では基礎レートを使う。
            if (framing.ArmYawBoostRatePerSecond > 0.0f && absYawError > boostStart)
            {
                const float ratio = (absYawError - boostStart) / (DirectX::XM_PI - boostStart);
                const float boostBlend = ratio * ratio * (3.0f - 2.0f * ratio);
                yawRate += framing.ArmYawBoostRatePerSecond * boostBlend;
            }
            m_Yaw = std::remainder(m_Yaw + yawError * Blend(yawRate, deltaTime), DirectX::XM_2PI);
        }
        // 俯角はロック用の角度へ寄せる。m_Pitch を動かすので、解除後もその角度から操作を続ける。
        // 高い敵ほど低い位置から見上げるよう、主役から敵への仰角を差し引く。
        const float enemyElevation = DirectX::XMConvertToDegrees(
            std::atan2(toEnemy.y, std::sqrt(toEnemy.x * toEnemy.x + toEnemy.z * toEnemy.z)));
        const float desiredPitch = DirectX::XMConvertToRadians(std::clamp(
            framing.ArmPitchDegrees - enemyElevation * framing.ArmPitchHeightScale,
            m_Settings.MinPitchDegrees, m_Settings.MaxPitchDegrees));
        m_Pitch += (desiredPitch - m_Pitch) * Blend(framing.ArmPitchSpeed, deltaTime);
        if (framing.MinArmLength > 0.0f && framing.MaxArmLength >= framing.MinArmLength)
        {
            // 近距離は最短アーム長を使い、そこから離れた分だけ設定の上限まで伸ばす。
            const float desiredLength = std::clamp(framing.MinArmLength +
                std::max(0.0f, distance - framing.NearLookDistance) * framing.ArmDistanceScale,
                framing.MinArmLength, framing.MaxArmLength);
            desiredLengthOffset = desiredLength - m_Arm.GetSettings().ArmLength;
        }
    }
    // 4.7 長さの差分を指数平滑化する。ロック解除後は差分を 0 に戻す。
    m_LockArmLengthOffset += (desiredLengthOffset - m_LockArmLengthOffset) * Blend(framing.ArmLengthSpeed, deltaTime);
    constexpr float kLockArmOffsetNearZero = 1.0e-4f;
    if (!frame.IsLocked && std::abs(m_LockArmLengthOffset) < kLockArmOffsetNearZero)
    {
        m_LockArmLengthOffset = 0.0f;
    }
    return {targetPosition, playerLookPosition, lockLookPosition};
}

GameplayCameraController::ArmResult GameplayCameraController::UpdateArm(const PlayableCharacterBase& player,
    const FrameInputs& frame, const ResetFlags& reset, const FramingResult& framingResult,
    bool isMouseTurnApplied, float deltaTime)
{
    // 4.7 距離に応じたアーム長は実行時だけ上書きし、通常の追従と障害物回避を使う。
    const float armLength = std::max(1.0e-4f, m_Arm.GetSettings().ArmLength + m_LockArmLengthOffset + frame.Shot.ArmLength);
    // 4.4 2D の移動モードでは構図を保つため、障害物回避によるアームの短縮を行わない。
    const AreaMovementMode movementMode = player.GetMovement().GetAreaMovementSettings().Mode;
    const bool is2D = movementMode == AreaMovementMode::SideAxis || movementMode == AreaMovementMode::TopDown2D;
    // 運鏡の角度は Arm へ渡す値だけに足し、m_Yaw／m_Pitch（プレイヤーの視角）は変えない。
    const float shotYaw = DirectX::XMConvertToRadians(frame.Shot.YawDegrees);
    // 角度固定の区域は区域の設定が決めるので、それ以外は設定の最高・最低の俯角を超えさせない。
    const bool isPitchLimited = m_AreaSettings.Mode != AreaCameraMode::FixedAngle;
    const float minPitch = isPitchLimited ? DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees) : DirectX::XMConvertToRadians(-88.0f);
    const float maxPitch = isPitchLimited ? DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees) : DirectX::XMConvertToRadians(88.0f);
    const float armPitch = std::clamp(m_Pitch + DirectX::XMConvertToRadians(frame.Shot.PitchDegrees), minPitch, maxPitch);
    // 4.1・4.3 SpringArm はヨー角とピッチ角で方向を作り、支点＋オフセットから後方へアームを伸ばす。
    // 支点のずれはワールド空間の deadZoneRadius まで許容する。focusCentering が 0 なら範囲内で支点を保つ。
    // SpringArm では支点のずれを pow(1 - focusCentering, deltaTime) で減らし、先端は指数平滑化で追従させる。
    // 4.4 SpringArm は RaycastCameraBlock で追従後のアーム先端まで調べる。
    // 安全な長さは線分長 * hitT - 余白。判定は線分だけなので、ニアクリップ面の四隅までは調べない。
    // デッドゾーンが有効なときは、遅れて壁に入り得る支点を避け、追従対象側を線分の始点にする。
    // 縮めるときは即座に適用し、障害物から離れるときは指数平滑化で長さを戻す。
    // マウス旋回は角度で補間済み。先端を直線で補間すると軌道の内側に入り、主役に近づく。
    const bool isRotationDirect = reset.IsResetRotating || isMouseTurnApplied;
    m_Arm.Update(framingResult.TargetPosition, m_Yaw + shotYaw, armPitch, m_Objects, &player, deltaTime,
        reset.IsReset || reset.IsSnap, armLength, !is2D, isRotationDirect);
    Vector3 position = m_Arm.GetEndPosition();
    // 運鏡の位置・注視点のずらしは水平基準座標：x は右、z は視線の水平な前方、y は世界の上。
    // 俯角に引きずられないので、高い俯角でも「上」は本当に上へ動く。真上・真下を向く場合は位置と注視点をずらさない。
    const CameraShotOffset& shot = frame.Shot;
    Vector3 shotLookAtOffset = Vector3::Zero;
    const Vector3 armForward = m_Arm.GetForwardDirection();
    Vector3 shotForward(armForward.x, 0.0f, armForward.z);
    if (shotForward.LengthSquared() > 1.0e-6f)
    {
        shotForward.Normalize();
        const Vector3 shotRight = Vector3::Up.Cross(shotForward);
        // shortcut: 位置のずらしは Arm の避障を通らないので、壁際では壁に入り得る。問題になったら Arm の避障へ渡す。
        position += shotRight * shot.Position.x + Vector3::Up * shot.Position.y + shotForward * shot.Position.z;
        shotLookAtOffset = shotRight * shot.LookAt.x + Vector3::Up * shot.LookAt.y + shotForward * shot.LookAt.z;
        // 位置のずらしで最高・最低の俯角を超える（真上を越えて反対側へ回る）場合は、その角度で止める。
        if (isPitchLimited)
        {
            position = ClampCameraElevation(position, m_Arm.GetEndPosition(), m_Arm.GetPivot(), armForward, minPitch, maxPitch);
        }
    }
    Vector3 lookAt = m_Arm.GetPivot() + m_Settings.LookAtOffset - m_Arm.GetSettings().TargetOffset;
    if (frame.CanLockCamera && m_Arm.GetSettings().DeadZoneRadius <= 0.0f)
    {
        // 4.3 半径が無効なら主役を見る。有効時は支点を見て、範囲内での位置のずれを許容する。
        lookAt = framingResult.TargetPosition + m_Settings.LookAtOffset;
    }
    lookAt += shotLookAtOffset;
    const Vector3 lockLookPosition = framingResult.LockLookPosition + shotLookAtOffset;
    const Vector3 direction = lookAt - position;
    // 臂が支点まで縮んだ場合も、位置を動かさずに有効な視線を作る。
    if (direction.LengthSquared() < 1.0e-6f || direction.Cross(Vector3::Up).LengthSquared() < 1.0e-6f)
    {
        lookAt = position + m_Arm.GetForwardDirection();
    }
    // 区域ごとに値が違うので、切り替えで視線が跳ばないよう角度と同じ速さで寄せる。
    const float viewPitchBlend = (reset.IsReset || reset.IsSnap) ? 1.0f : Blend(m_AreaSettings.AngleSmoothSpeed, deltaTime);
    m_ViewPitchOffsetDegrees += (m_Settings.ViewPitchOffsetDegrees - m_ViewPitchOffsetDegrees) * viewPitchBlend;
    if (m_ViewPitchOffsetDegrees != 0.0f)
    {
        // 注視点までの距離は保ち、真上・真下を越えない範囲で視線だけを上下へ回す。
        const Vector3 view = lookAt - position;
        const float viewLength = view.Length();
        const float viewYaw = std::atan2(view.x, view.z);
        const float pitchLimit = DirectX::XM_PIDIV2 - 0.002f;
        const float viewPitch = std::clamp(std::asin(std::clamp(view.y / viewLength, -1.0f, 1.0f)) +
            DirectX::XMConvertToRadians(m_ViewPitchOffsetDegrees), -pitchLimit, pitchLimit);
        lookAt = position + Vector3{std::sin(viewYaw) * std::cos(viewPitch), std::sin(viewPitch),
            std::cos(viewYaw) * std::cos(viewPitch)} * viewLength;
    }
    return {position, lookAt, lockLookPosition};
}

// 最終的な注視点を返す。camera にはまだ前フレームの視線が入っている。
Vector3 GameplayCameraController::UpdateLockLook(const Camera& camera, const PlayableCharacterBase& player,
    const FrameInputs& frame, const FramingResult& framingResult, const ArmResult& arm, float deltaTime)
{
    const CameraLockFramingSettings& framing = player.GetCameraLockFramingSettings();
    const Vector3& position = arm.Position;
    Vector3 lookAt = arm.LookAt;
    if (frame.IsLocked)
    {
        m_IsLockLookTransition = true;
    }
    if (m_IsLockLookTransition)
    {
        Vector3 playerDirection = lookAt - position;
        playerDirection.Normalize();
        const float playerYaw = std::atan2(playerDirection.x, playerDirection.z);
        const float playerPitch = std::asin(std::clamp(playerDirection.y, -1.0f, 1.0f));
        // 真上・真下でも view 行列の up と平行にならないようにする。
        const float pitchLimit = DirectX::XM_PIDIV2 - 0.002f;
        float yaw = playerYaw;
        float pitch = playerPitch;
        if (frame.IsLocked)
        {
            // 4.7 移動後のカメラ位置から目標方向を求め、前フレームの視線から指数平滑化で寄せる。
            // アームの最短方向への旋回と、ここでの視線の角度補間は別々に行う。
            Vector3 currentDirection = camera.GetTarget() - camera.GetPosition();
            currentDirection.Normalize();
            Vector3 desiredDirection = arm.LockLookPosition - position;
            if (desiredDirection.LengthSquared() > 1.0e-6f)
            {
                desiredDirection.Normalize();
            }
            else
            {
                desiredDirection = currentDirection;
            }
            const float currentYaw = std::atan2(currentDirection.x, currentDirection.z);
            const float currentPitch = std::asin(std::clamp(currentDirection.y, -1.0f, 1.0f));
            const float desiredYaw = (desiredDirection.x * desiredDirection.x +
                desiredDirection.z * desiredDirection.z > 1.0e-6f) ?
                std::atan2(desiredDirection.x, desiredDirection.z) : currentYaw;
            const float desiredPitch = std::clamp(
                std::asin(std::clamp(desiredDirection.y, -1.0f, 1.0f)), -pitchLimit, pitchLimit);
            const float blend = Blend(framing.LockLookSpeed, deltaTime);
            yaw = currentYaw + std::remainder(desiredYaw - currentYaw, DirectX::XM_2PI) * blend;
            pitch = currentPitch + (desiredPitch - currentPitch) * blend;
            // 4.7 補間後の視線を水平面に投影し、カメラから見た二人の水平角を使って片寄りを補正する。
            if (framing.LockLookRecenterRatePerSecond > 0.0f)
            {
                const Vector3 forward{std::sin(yaw), 0.0f, std::cos(yaw)};
                const Vector3 right{forward.z, 0.0f, -forward.x};
                const Vector3 toPlayer = framingResult.PlayerLookPosition - position;
                const Vector3 toEnemy = *frame.LockPosition - position;
                const float playerDepth = toPlayer.Dot(forward);
                const float enemyDepth = toEnemy.Dot(forward);
                // 二人とも水平面でカメラの前方にいるときに補正する。
                if (playerDepth > 0.0f && enemyDepth > 0.0f)
                {
                    const float playerAngle = std::atan2(toPlayer.Dot(right), playerDepth);
                    const float enemyAngle = std::atan2(toEnemy.Dot(right), enemyDepth);
                    // 水平角は右が正で左が負。0 を二人の角度の範囲に収めると、同じ側のときだけ 0 に近い方の角度が残る。
                    // 二人の間を向いていれば補正は 0。二人が画面に収まるかはカメラ位置と視野角で決まる。
                    const float minAngle = std::min(playerAngle, enemyAngle);
                    const float maxAngle = std::max(playerAngle, enemyAngle);
                    const float recenterAngle = std::clamp(0.0f, minAngle, maxAngle);
                    // 補正専用の速さで水平角だけを寄せる。
                    yaw += recenterAngle * Blend(framing.LockLookRecenterRatePerSecond, deltaTime);
                }
            }
            m_LockLookOffset = {std::remainder(yaw - playerYaw, DirectX::XM_2PI), pitch - playerPitch};
        }
        else
        {
            // 4.7 ロック解除時は、通常の視線との差だけを解除専用の速さで減らす。
            // マウス操作中も解除が終わり、通常のカメラ操作へ戻れる。
            m_LockLookOffset *= 1.0f - Blend(framing.UnlockLookSpeed, deltaTime);
            constexpr float kLockLookOffsetNearZero = 1.0e-4f;
            if (std::abs(m_LockLookOffset.x) < kLockLookOffsetNearZero && std::abs(m_LockLookOffset.y) < kLockLookOffsetNearZero)
            {
                m_LockLookOffset = Vector2::Zero;
                m_IsLockLookTransition = false;
            }
            yaw += m_LockLookOffset.x;
            pitch = std::clamp(pitch + m_LockLookOffset.y, -pitchLimit, pitchLimit);
        }
        lookAt = position + Vector3{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
            std::cos(yaw) * std::cos(pitch)};
    }
    return lookAt;
}

void GameplayCameraController::UpdateFieldOfView(Camera& camera, const FrameInputs& frame, const ResetFlags& reset, float deltaTime)
{
    // 4.1 エリア間で補間するのは透視カメラの基準となる垂直視野角。前フレームの演出分は差し引いておく。
    float fov = camera.GetFieldOfView() - m_ShotFieldOfViewRadians;
    if (m_IsFovTransition)
    {
        const float desiredFov = DirectX::XMConvertToRadians(m_AreaSettings.FieldOfViewDegrees);
        fov += (desiredFov - fov) * Blend(m_AreaSettings.FieldOfViewSmoothSpeed, deltaTime);
        if (reset.IsReset || std::abs(fov - desiredFov) < 1.0e-5f)
        {
            fov = desiredFov;
            m_IsFovTransition = false;
        }
    }
    // 4.9 camera_shots.json で指定するダッシュなどの視野角オフセットを、エリアの基準値に重ねる。
    const float shotFov = std::clamp(fov + DirectX::XMConvertToRadians(frame.Shot.FieldOfViewDegrees),
        DirectX::XMConvertToRadians(1.0f), DirectX::XMConvertToRadians(179.0f));
    // 範囲で切った後の実際の差を覚え、次のフレームに正しく引けるようにする。
    m_ShotFieldOfViewRadians = shotFov - fov;
    if (shotFov != camera.GetFieldOfView())
    {
        camera.SetPerspective(shotFov, camera.GetNearPlane(), camera.GetFarPlane());
    }
}

// ----- 区域設定の検証と取得 -----

bool GameplayCameraController::IsValidAreaCameraSettings(const AreaCameraSettings& settings)
{
    if (!IsValidControllerSettings(settings.Controller) ||
        (settings.Mode != AreaCameraMode::Orbit && settings.Mode != AreaCameraMode::FixedAngle) ||
        (settings.InputMode != AreaCameraInputMode::Orbit && settings.InputMode != AreaCameraInputMode::LookAhead &&
            settings.InputMode != AreaCameraInputMode::None) ||
        (settings.Mode == AreaCameraMode::FixedAngle && settings.InputMode == AreaCameraInputMode::Orbit) ||
        !std::isfinite(settings.FieldOfViewDegrees) || settings.FieldOfViewDegrees < 1.0f || settings.FieldOfViewDegrees > 179.0f ||
        !std::isfinite(settings.YawDegrees) || !std::isfinite(settings.PitchDegrees) ||
        settings.PitchDegrees < -88.0f || settings.PitchDegrees > 88.0f ||
        !std::isfinite(settings.AngleSmoothSpeed) || settings.AngleSmoothSpeed < 0.0f ||
        !std::isfinite(settings.FieldOfViewSmoothSpeed) || settings.FieldOfViewSmoothSpeed < 0.0f ||
        (settings.LookAheadSpace != AreaLookAheadSpace::CameraLocal && settings.LookAheadSpace != AreaLookAheadSpace::WorldXZ) ||
        !std::isfinite(settings.LookAheadMaxOffset.x) || settings.LookAheadMaxOffset.x < 0.0f ||
        !std::isfinite(settings.LookAheadMaxOffset.y) || settings.LookAheadMaxOffset.y < 0.0f ||
        !std::isfinite(settings.LookAheadSmoothSpeed) || settings.LookAheadSmoothSpeed < 0.0f)
    {
        return false;
    }
    if (settings.PositionYaw)
    {
        const CameraPositionYawSettings& yaw = *settings.PositionYaw;
        const float lengthSquared = Vector3(yaw.End.x - yaw.Start.x, 0.0f, yaw.End.z - yaw.Start.z).LengthSquared();
        if (settings.Mode != AreaCameraMode::FixedAngle || !std::isfinite(lengthSquared) ||
            lengthSquared <= 1.0e-6f || !std::isfinite(yaw.EndYawDegrees))
        {
            return false;
        }
    }
    SpringArm arm;
    return arm.SetSettings(settings.Arm);
}

AreaCameraSettings GameplayCameraController::GetAreaCameraSettings() const
{
    AreaCameraSettings settings = m_AreaSettings;
    settings.Controller = m_Settings;
    settings.Arm = m_Arm.GetSettings();
    return settings;
}
