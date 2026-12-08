/// @file
/// @brief 地上ダッシュの開始、移動と終了、および空中ダッシュ共用の移動と接地処理。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

namespace
{
    // 2D の Area（横軸・レール）。移動は軸の正逆だけで、途中の向きを通ると軌道から外れる。
    bool IsAxisConstrained(const CharacterMovementComponent& movement)
    {
        const AreaMovementMode mode = movement.GetAreaMovementSettings().Mode;
        return mode == AreaMovementMode::SideAxis || mode == AreaMovementMode::Rail;
    }

    float SmoothStep(float ratio)
    {
        ratio = std::clamp(ratio, 0.0f, 1.0f);
        return ratio * ratio * (3.0f - 2.0f * ratio);
    }

    // V1 の加速・減速曲線。踏み込みが終わった startSeconds から加速し、endSeconds で endSpeed まで減速する。
    // 短い回避で両方が重なるときは遅い方を使う。区間の中点で速度を評価する。
    float GetDashSpeedAt(float seconds, const LucianActionSettings& dashSettings, float startSeconds, float endSeconds, float endSpeed)
    {
        if (seconds < startSeconds) return 0.0f;

        float accelerationSpeed = dashSettings.MaxSpeed;
        if (dashSettings.AccelerationSeconds > 0.0f)
        {
            accelerationSpeed *= SmoothStep((seconds - startSeconds) / dashSettings.AccelerationSeconds);
        }
        float decelerationSpeed = dashSettings.MaxSpeed;
        if (dashSettings.DecelerationSeconds > 0.0f)
        {
            decelerationSpeed = endSpeed + (dashSettings.MaxSpeed - endSpeed) * SmoothStep((endSeconds - seconds) / dashSettings.DecelerationSeconds);
        }
        return std::min(accelerationSpeed, decelerationSpeed);
    }
}

// ===== 開始 =====

bool LucianActionController::BeginDashForward(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::DashForward)) return false;

    // 終了時に方向を入れていれば Run へつなぐ。反推で止めたときだけ取り消す。
    m_IsDashReversed = false;
    // 回避の終わりは毎回同じ姿勢で、元の止まる演出と合わせてある。走行から止まったときの鏡像の選択を残さない。
    m_Character.m_AnimationController.SelectOriginalClip(LucianAnimationState::RunToStop);
    InitializeActionState(ActionState::DashForward);
    ResetForActionStart();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

bool LucianActionController::BeginDashBackward(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::DashBackward)) return false;

    InitializeActionState(ActionState::DashBackward);
    m_IsDashReversed = false;
    ResetForActionStart();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 長さを入力で決め、終わったら走行・止まる演出・待機のどれへつなぐかを決めて終える。
void LucianActionController::UpdateDash(const Input& input)
{
    UpdateDashLength(input);
    if (GetCurrentPhaseElapsedSeconds() < GetCurrentPhaseDurationSeconds()) return;

    if (HasDirection(input.Direction))
    {
        // 後方回避は背中側へ進むため、回避の向きではなく入力の向きを走行方向にする。
        Vector3 runDirection(input.Direction.x, 0.0f, input.Direction.z);
        runDirection.Normalize();
        m_HasRunIntent = true;
        m_PreviousRunDirection = runDirection;
        m_RunDirectionMemorySeconds = m_Character.m_ActionSettings.Run.DirectionMemorySeconds;
    }
    m_IsRunToStopRequested = CanStopDashWithRunToStop(input.Direction);
    const bool isKeepingRunCameraShot = (m_ActionState == ActionState::DashForward) && CanContinueDashAsRun(input.Direction);
    FinishAction(isKeepingRunCameraShot);
}

// 2D では回避中もレールへ戻す補正を掛ける。
void LucianActionController::MoveDash(MoveStep& step)
{
    step.IsRailAlignRequested = IsAxisConstrained(m_Character.GetMovement());
    step.Velocity = UpdateDashVelocity(step.DeltaTime, step.Input);
    // 地上で踏み込みを終えた瞬間の凹みと砂ぼこりに使う。
    m_Character.m_IsRushDustActiveThisFrame = step.DeltaTime > 0.0f && m_PhaseElapsedSeconds > m_DashPlantSeconds;
    m_Character.m_HasGroundPushedOffThisFrame =
        m_Character.m_IsRushDustActiveThisFrame && m_PreviousPhaseSeconds <= m_DashPlantSeconds;
}

// 回避の後に接ぐAnimationを選ぶ。方向を入れていれば Run、方向を放した前方回避なら RunToStop。
// いつ先に混ぜ始めるかは遷移設定（BeforeEnd：回避の終わりの earlySeconds 前）が決める。Actionは元の時間で終える。
// RunToStop の先行表示では Actor は回避の速度のまま進み、表示の腰の位置は LucianAnimationController が固定する（m_EarlyStopRootAnchor）。
void LucianActionController::SelectDashEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const
{
    earlyTransitionTarget.Animation.reset();
    if (CanContinueDashAsRun(input.Direction))
    {
        earlyTransitionTarget.Animation = LucianAnimationState::Run;
    }
    else if (CanStopDashWithRunToStop(input.Direction))
    {
        earlyTransitionTarget.Animation = LucianAnimationState::RunToStop;
    }
}

// ----- 空中回避（前後共通）。Update と開始は LucianAction_AirDashForward.cpp／LucianAction_AirDashBackward.cpp -----

// 回避の間は高度を保つ（上下速度 0）。終わった後は通常の重力が速さ 0 から始まり、跳躍の頂点のように落ち始める。
void LucianActionController::MoveAirDash(MoveStep& step)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    const Vector3 velocity = UpdateDashVelocity(step.DeltaTime, step.Input);
    constexpr float kHoldAltitude = 0.0f;
    CharacterMovementComponent::MoveRequest request;
    request.HorizontalVelocity = velocity;
    request.IsRailAlignRequested = IsAxisConstrained(movement);
    request.VerticalVelocity = kHoldAltitude;
    movement.Update(m_Character, step.StageCollision, request, step.DeltaTime);
}

// 接地したら終える。方向を入れていれば走行へつなぐ。
bool LucianActionController::CheckGroundAirDash(const MovementInput& movementInput)
{
    if (!m_Character.GetMovement().IsGrounded()) return true;

    if (movementInput.HasMoveInput)
    {
        m_HasRunIntent = true;
    }
    FinishAction();
    return false;
}

// ===== 細部 =====

// 開始方向をそろえ、踏み込みと長さの時計を始める。
void LucianActionController::EnterDash(const Vector3& direction)
{
    if (IsGroundDash(m_ActionState))
    {
        m_GroundDashStartCapsule = m_Character.GetMovement().GetCapsule();
    }
    if (m_ActionState == ActionState::DashForward || m_ActionState == ActionState::AirDashForward)
    {
        m_DashDirection = direction;
        Vector3 rotation = m_Character.GetWorldRotation();
        rotation.y = std::atan2(-direction.x, -direction.z);
        m_Character.SetWorldRotation(rotation);
    }
    else
    {
        m_DashDirection = Vector3::TransformNormal(Vector3::Backward, Matrix::CreateRotationY(m_ActionStartYaw));
    }
    // 2D では開始方向を軸へそろえる。向きが軸から少しずれていても、軌道に沿って下がる。
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    if (IsAxisConstrained(movement))
    {
        const Vector3 axisDirection = movement.ConstrainAreaDirection(m_DashDirection);
        if (HasDirection(axisDirection))
        {
            m_DashDirection = axisDirection;
            Vector3 rotation = m_Character.GetWorldRotation();
            const float yaw = std::atan2(-axisDirection.x, -axisDirection.z);
            rotation.y = (m_ActionState == ActionState::DashBackward || m_ActionState == ActionState::AirDashBackward) ? yaw + DirectX::XM_PI : yaw;
            m_Character.SetWorldRotation(rotation);
        }
    }
    // 地面を踏み込んで今の速度を止めてから蹴り出す。踏み込みは開始速度によらず同じ長さで、静止からでも溜める。
    m_DashEntryVelocity = m_Character.GetMovement().GetVelocity();
    m_DashEntryVelocity.y = 0.0f;
    m_DashPlantSeconds = 0.0f;
    m_DashEndSeconds = 0.0f;
    m_IsRunToStopRequested = false;
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_ActionState);
    if (!settings || settings->Phases.empty()) return;

    m_DashPlantSeconds = settings->PlantSeconds;
    m_DashEndSeconds = settings->Phases.front().DurationSeconds;
}

Vector3 LucianActionController::UpdateDashVelocity(float deltaTime, const MovementInput& movementInput)
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_ActionState);
    if (!settings)
    {
        FinishAction();
        return Vector3::Zero;
    }
    Vector3 targetDirection(movementInput.Direction.x, 0.0f, movementInput.Direction.z);
    const bool hasTargetDirection = HasDirection(targetDirection);
    if (hasTargetDirection)
    {
        targetDirection.Normalize();
    }
    // 前方回避の反推：DirectionDot を超えて一気に倒したら加速をやめて減速する。終了時に入力があれば走行へつなぐ。
    // 少しずつ回した入力は下の旋回が追い付くため、ここには来ない。後方回避は反推を扱わない。
    const bool isReversed = m_ActionState == ActionState::DashForward && !m_IsDashReversed && hasTargetDirection &&
        m_DashDirection.Dot(targetDirection) <= settings->DirectionDot;
    if (isReversed)
    {
        m_IsDashReversed = true;
        m_DashEndSeconds = std::min(m_DashEndSeconds, m_PreviousPhaseSeconds + settings->DecelerationSeconds);
    }
    // 入力の方向へ TurnDegreesPerSecond の角速度で曲がる。速さは落とさない。止めている前方回避は曲げない。
    // 後方回避は進む向きの反対を向いたまま曲がり、背中から下がる見た目を保つ。
    if (hasTargetDirection && (!m_IsDashReversed || IsAirAction(m_ActionState)))
    {
        const float currentYaw = std::atan2(-m_DashDirection.x, -m_DashDirection.z);
        const float turnDelta = std::remainder(std::atan2(-targetDirection.x, -targetDirection.z) - currentYaw, DirectX::XM_2PI);
        // 2D の入力は軸の正逆だけなので、曲げずにその場で向きを替える（途中の向きで軌道を外れない）。
        const float maxTurn = IsAxisConstrained(m_Character.GetMovement()) ? DirectX::XM_PI :
            DirectX::XMConvertToRadians(settings->TurnDegreesPerSecond) * deltaTime;
        const float yaw = currentYaw + std::clamp(turnDelta, -maxTurn, maxTurn);
        m_DashDirection = Vector3(-std::sin(yaw), 0.0f, -std::cos(yaw));
        Vector3 rotation = m_Character.GetWorldRotation();
        rotation.y = (m_ActionState == ActionState::DashBackward || m_ActionState == ActionState::AirDashBackward) ? yaw + DirectX::XM_PI : yaw;
        m_Character.SetWorldRotation(rotation);
    }
    const float start = std::clamp(m_PreviousPhaseSeconds, 0.0f, m_DashEndSeconds);
    const float end = std::clamp(m_PhaseElapsedSeconds, 0.0f, m_DashEndSeconds);
    // 終了をまたぐフレームは、残りの有効時間を含めた平均速度にする。
    const float activeTimeRatio = (deltaTime > 0.0f) ? (end - start) / deltaTime : 0.0f;
    const float middle = (start + end) * 0.5f;
    // Run へつなぐときは Run の速さ、止まる演出へつなぐときは素材の出だしの速さまでの減速で受け渡す。
    float endSpeed = 0.0f;
    if (CanContinueDashAsRun(movementInput.Direction))
    {
        endSpeed = std::min(m_Character.m_ActionSettings.Run.MaxSpeed, settings->MaxSpeed);
    }
    else if (CanStopDashWithRunToStop(movementInput.Direction))
    {
        // 素材の速さはモデル空間。Root Motion と同じく Actor の拡縮を掛けてワールドの速さにする。
        const float stopSpeed = m_Character.m_AnimationController.GetRunToStopStartSpeed() * m_Character.GetWorldScale().x;
        endSpeed = std::min(stopSpeed, settings->MaxSpeed);
    }
    else if (IsAirAction(m_ActionState))
    {
        // 空中には地面の抵抗がないため、0 まで落とさず空中移動の速さで受け渡す。
        // 0 まで落とすと、衝刺 → 失速 → 空中移動で再加速、と速さが上下して見える。
        const LucianActionSettingsSet& actions = m_Character.m_ActionSettings;
        endSpeed = std::min({actions.Run.MaxSpeed, actions.AirIdle.MaxSpeed, settings->MaxSpeed});
    }
    Vector3 velocity = m_DashDirection * GetDashSpeedAt(middle, *settings, m_DashPlantSeconds, m_DashEndSeconds, endSpeed);
    // 踏み込みの間は、開始時の速度を前半で大きく落とし、後半はゆっくり 0 へ寄せる（足で踏みとどまる感じ）。
    if (middle < m_DashPlantSeconds)
    {
        const float remainingRatio = 1.0f - middle / m_DashPlantSeconds;
        velocity += m_DashEntryVelocity * (remainingRatio * remainingRatio);
    }
    return velocity * activeTimeRatio;
}

bool LucianActionController::CanContinueDashAsRun(const Vector3& direction) const
{
    // 長さを問わず、終了時に方向を入れていれば前方・後方とも Run へつなぐ。入力無効時は方向が 0 になる。
    return IsDash(m_ActionState) && !IsAirAction(m_ActionState) && !m_IsDashReversed && HasDirection(direction);
}

// 方向を放して終わる前方回避は、止まる演出（RunToStop）へ受け渡す。反推で止めた回避は除く。
bool LucianActionController::CanStopDashWithRunToStop(const Vector3& direction) const
{
    return m_ActionState == ActionState::DashForward && !m_IsDashReversed && !HasDirection(direction);
}

// 回避の長さ（地上・空中の前後とも共通）。
// 最短の長さ（MinDurationSeconds、無敵の区間）は必ず進む。その後は「回避ボタンを押したまま」かつ「方向を入れたまま」の間だけ
// Phase の長さまで伸びる。どちらかを放したら減速して終え、入れ直しても伸ばさない（m_DashEndSeconds は縮むだけ）。
// 最短の回避が減速に入る時点までは入力を見ない。方向なしで始めた後方回避も、その後に方向を入れれば伸ばせる。
void LucianActionController::UpdateDashLength(const Input& input)
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_ActionState);
    if (!settings) return;

    const float elapsed = GetCurrentPhaseElapsedSeconds();
    const bool isDecisionReached = elapsed + settings->DecelerationSeconds >= settings->MinDurationSeconds;
    const bool isExtending = input.IsDashHeld && HasDirection(input.Direction);
    if (isDecisionReached && !isExtending)
    {
        const float releaseEndSeconds = std::max(elapsed + settings->DecelerationSeconds, settings->MinDurationSeconds);
        m_DashEndSeconds = std::min(m_DashEndSeconds, releaseEndSeconds);
    }
}

// 最短の長さの間だけ無敵（受撃判定を閉じる）。伸ばした分は無敵ではない。
bool LucianActionController::IsDashInvincible() const
{
    if (!IsDash(m_ActionState)) return false;

    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_ActionState);
    return settings && GetCurrentPhaseElapsedSeconds() < settings->MinDurationSeconds;
}
