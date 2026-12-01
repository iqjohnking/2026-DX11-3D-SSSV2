#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Animation = LucianAnimationState;
using Mode = LucianCharacter::Mode;
using Vector3 = DirectX::SimpleMath::Vector3;

namespace
{
    // 通常移動の速さを目標へ近づける。停止・低速からは歩法の StartSpeed で踏み出し、Acceleration で目標まで上げる。
    // 目標より速いとき（Run から Walk へ、回避の直後など）は Deceleration で下げる。0 はどちらも即座に目標へ。
    float StepLocomotionSpeed(float currentSpeed, float targetSpeed, const LucianActionSettings& gait, float deltaTime)
    {
        if (currentSpeed < targetSpeed)
        {
            currentSpeed = std::max(currentSpeed, std::min(gait.StartSpeed, targetSpeed));
            if (gait.Acceleration > 0.0f)
            {
                return std::min(currentSpeed + gait.Acceleration * deltaTime, targetSpeed);
            }
            return targetSpeed;
        }
        if (gait.Deceleration > 0.0f)
        {
            return std::max(currentSpeed - gait.Deceleration * deltaTime, targetSpeed);
        }
        return targetSpeed;
    }

    float GetHorizontalSpeed(const Vector3& velocity)
    {
        return Vector3(velocity.x, 0.0f, velocity.z).Length();
    }
}

// 地上ジャンプは要求だけを立てる。速度と表示は、この後の移動更新で一度だけ適用する。
bool LucianActionController::BeginJumpStart()
{
    if (IsExclusive(m_ActionState))
    {
        FinishAction();
    }
    m_BufferedAction.reset();
    m_IsGroundJumpRequested = true;
    return true;
}

// 二段ジャンプは同じ素材でも再始動する。地上ジャンプ用の初期化へは通さない。
bool LucianActionController::BeginDoubleJump()
{
    ClearBufferedAction();
    const LucianActionPhaseSettings* phase = m_Character.m_ActionSettings.DoubleJump.FindPhase(LucianPhase::Main);
    if (!phase) return false;

    m_Character.m_Playbacks[static_cast<std::size_t>(Animation::JumpStart)] = phase->Playback;
    // 同じ跳躍Animationの途中でも、先頭から混合し直す。上昇速度は移動側が次の更新で与える。
    if (!m_Character.m_AnimationController.RestartTransition(Animation::JumpStart, MakeAnimationTransition(Animation::JumpStart, phase)))
    {
        return false;
    }
    m_IsDoubleJumpRequested = true;
    m_HasUsedDoubleJump = true;
    m_ActionState = ActionState::DoubleJump;
    m_ActionPhase = ActionPhase::Main;
    m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
    BeginActionEvents(true);
    return true;
}

// 接続規則から走行へ戻す。通常状態の選択は既存の移動処理に任せる。
bool LucianActionController::BeginRun()
{
    if (!BeginActionAnimation(ActionState::Run, false)) return false;

    FinishAction();
    m_HasRunIntent = true;
    return true;
}

// 戦闘待機は表示だけを切り替え、Action時計と先行入力は引き継ぐ。
bool LucianActionController::BeginCombatIdle()
{
    if (!BeginActionAnimation(ActionState::CombatIdle, false)) return false;

    InitializeActionState(ActionState::CombatIdle);
    m_Character.SetMode(Mode::Combat);
    BeginActionEvents(true);
    return true;
}

// 通常状態は主に UpdateLocomotionState が選ぶ。開始要求を受けた場合も従来の初期化を保つ。
bool LucianActionController::BeginLocomotionAction(ActionState actionState)
{
    if (!BeginActionAnimation(actionState)) return false;

    InitializeActionState(actionState);
    ResetForActionStart();
    BeginActionEvents(true);
    return true;
}

// 地上でActionが終わった後の表示。前方ダッシュからの Run 接続意図も同じ規則で読む。
LucianAnimationState LucianActionController::GetGroundAnimation(const Input& input) const
{
    const bool hasMoveInput = HasDirection(input.Direction);
    const bool isRun = m_HasRunIntent || CanContinueDashAsRun(input.Direction);
    // 地上でActionが終わった後に表示する通常状態。
    if (!hasMoveInput)
    {
        if (m_Character.IsCombatModeActive())
        {
            return Animation::CombatIdle;
        }
        return Animation::Idle;
    }
    if (input.IsWalkRequested && !m_HasRunIntent)
    {
        return Animation::Walk;
    }
    if (isRun)
    {
        return Animation::Run;
    }
    return Animation::Jog;
}

// 通常状態の先行表示。正式な跳躍・着地・収刀の時刻は変更しない。
void LucianActionController::SelectLocomotionEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const
{
    const LucianAnimationController& animationController = m_Character.m_AnimationController;
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    if (!movement.IsGrounded() && animationController.GetAnimationState() == Animation::JumpStart)
    {
        earlyTransitionTarget.Animation = Animation::AirIdle;
    }
    else if (movement.IsGrounded() &&
        (animationController.GetAnimationState() == Animation::Land || animationController.GetAnimationState() == Animation::RunToStop))
    {
        earlyTransitionTarget.Animation = GetGroundAnimation(input);
    }
    else if (animationController.GetAnimationState() == Animation::CombatIdle && !HasDirection(input.Direction) && movement.IsGrounded())
    {
        earlyTransitionTarget.Animation = Animation::Idle;
    }
}

void LucianActionController::ApplyMovement(
    float deltaTime,
    const StageCollisionData& stageCollision,
    const MovementInput& movementInput,
    float attackMoveSpeed)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    // 空中Actionは自身の移動だけを行う。通常移動の旋回・レール補正・ジャンプ先行入力は適用しない。
    if (IsAirAction(m_ActionState))
    {
        if (m_ActionState == ActionState::AirDashForward || m_ActionState == ActionState::AirDashBackward)
        {
            const Vector3 velocity = UpdateDashVelocity(deltaTime, movementInput);
            const AreaMovementMode areaMode = movement.GetAreaMovementSettings().Mode;
            const bool isAxisConstrained = areaMode == AreaMovementMode::SideAxis || areaMode == AreaMovementMode::Rail;
            // 回避の間は高度を保つ（上下速度 0）。終わった後は通常の重力が速さ 0 から始まり、跳躍の頂点のように落ち始める。
            constexpr float kHoldAltitude = 0.0f;
            movement.Update(m_Character.GetTransform(), stageCollision, velocity, false, deltaTime, std::nullopt, true, isAxisConstrained,
                kHoldAltitude);
        }
        else if (m_ActionState == ActionState::AirHeavyAttack)
        {
            ApplyAirHeavyAttackMovement(stageCollision, deltaTime);
        }
        else if (m_ActionState == ActionState::AirAttack)
        {
            ApplyAirAttackMovement(stageCollision, deltaTime);
        }
        else if (m_ActionState == ActionState::JustEvadeAttack)
        {
            ApplyJustEvadeAttackMovement(stageCollision, deltaTime);
        }
        else
        {
            ApplyPodHoldMovement(stageCollision, movementInput, deltaTime);
        }
        if (movement.IsGrounded())
        {
            m_HasUsedDoubleJump = false;
            m_HasUsedAirDash = false;
            m_AirAttackHopScale = 1.0f;
        }
        m_LocomotionSpeed = GetHorizontalSpeed(movement.GetVelocity());
        return;
    }
    const LucianActionSettings* groundSpeedSettings = &m_Character.m_ActionSettings.Jog;
    if (movementInput.IsWalkRequested)
    {
        // TODO:: 時間があらばWALKのIKを調整しよう
        groundSpeedSettings = &m_Character.m_ActionSettings.Walk;
    }
    else if (movementInput.IsRunRequested)
    {
        groundSpeedSettings = &m_Character.m_ActionSettings.Run;
    }
    const LucianActionSettings& groundSpeed = *groundSpeedSettings;
    const AreaMovementMode areaMode = movement.GetAreaMovementSettings().Mode;
    const bool isAxisConstrained = areaMode == AreaMovementMode::SideAxis || areaMode == AreaMovementMode::Rail;
    bool isRailAlignRequested = false;
    // 通常移動は歩法ごとの踏み出し・加減速と、V1 の曲線旋回。空中には既存の速度上限を適用する。
    const bool isAirSpeedUsed = !movement.IsGrounded() || movementInput.IsJumpRequested;
    const float speed = isAirSpeedUsed ? std::min(groundSpeed.MaxSpeed, m_Character.m_ActionSettings.AirIdle.MaxSpeed) :
        groundSpeed.MaxSpeed;
    const LucianAnimationController::RootMotionDelta rootMotion = m_Character.m_AnimationController.ConsumeRootMotionDelta();
    // 崖の制限は正式なAction設定から決める。表示中のAnimationは参照しない。
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    bool canFallOffLedge = phase && phase->IsLedgeFallAllowed;
    // Actionは水平速度だけを決める。停止・収刀・取消後に前の速度を残さない。
    Vector3 velocity = Vector3::Zero;
    bool isLocomotionVelocity = false;
    if (m_ActionState == ActionState::RunTurn180)
    {
        velocity = UpdateRootMotionRotationAndVelocity(rootMotion.Translation, rootMotion.Yaw, deltaTime);
    }
    // 止まる演出は素材の踏みとどまる移動で進む（向きは変えない）。移動入力が入った更新は下の通常移動へ戻す。
    // 止まる演出は Action ではなく通常状態なので、Action の種類ではなく再生中の素材で判定する。
    else if (!movementInput.HasMoveInput && m_Character.m_AnimationController.GetAnimationState() == Animation::RunToStop)
    {
        const LucianAnimationController& animationController = m_Character.m_AnimationController;
        if (m_IsRunToStopCarrying && animationController.IsTransitioning())
        {
            // 走行・Jog との混合中：混合中の姿勢の腰（原地で揺れる走行の腰が混ざる）を Root Motion にすると、
            // 速さが一度 0 近くまで落ちてから滑り出す。放したときの速さから素材の出だしの速さへ滑らかに減速して運ぶ。
            // 腰は混合の初めの位置に固定されたまま（LucianAnimationController::CorrectPose）。素材の移動は使わない。
            const float stopSpeed = animationController.GetRunToStopStartSpeed() * m_Character.GetTransform().GetScale().x;
            const float progress = animationController.GetTransitionProgress();
            const float smooth = progress * progress * (3.0f - 2.0f * progress);
            velocity = m_RunToStopCarryDirection * (m_RunToStopCarrySpeed + (stopSpeed - m_RunToStopCarrySpeed) * smooth);
        }
        else
        {
            // 混合が済んだら素材の移動（Root Motion）で進む。差分は毎フレーム取っているため、ここから続けて使える。
            m_IsRunToStopCarrying = false;
            velocity = UpdateRootMotionRotationAndVelocity(rootMotion.Translation, rootMotion.Yaw, deltaTime);
        }
    }
    else if (IsDash(m_ActionState))
    {
        // 2D では回避中もレールへ戻す補正を掛ける。
        isRailAlignRequested = isAxisConstrained;
        velocity = UpdateDashVelocity(deltaTime, movementInput);
    }
    else if (m_ActionState == ActionState::SpinAttack)
    {
        velocity = UpdateSpinAttackRotationAndVelocity();
    }
    else if (IsHeavyRushing())
    {
        velocity = UpdateHeavyRushVelocity(deltaTime);
    }
    else if (IsInNonRecoveryAttackPhase())
    {
        velocity = UpdateAttackTurnAndVelocity(attackMoveSpeed, deltaTime);
    }
    else if (!IsExclusive(m_ActionState) && movementInput.HasMoveInput)
    {
        isRailAlignRequested = true;
        const LucianActionPhaseSettings* groundPhase = groundSpeed.FindPhase(LucianPhase::Main);
        canFallOffLedge = groundPhase && groundPhase->IsLedgeFallAllowed;
        Vector3 direction = movementInput.Direction;
        direction.y = 0.0f;
        direction.Normalize();
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        const float targetYaw = std::atan2(-direction.x, -direction.z);
        const float maxTurn = DirectX::XMConvertToRadians(groundSpeed.TurnDegreesPerSecond) * deltaTime;
        float movementYaw = targetYaw;
        float speedScale = 1.0f;
        if (movement.IsGrounded() && !isAxisConstrained && HasDirection(m_PreviousMoveDirection))
        {
            const float previousYaw = std::atan2(-m_PreviousMoveDirection.x, -m_PreviousMoveDirection.z);
            float turnDelta = std::remainder(targetYaw - previousYaw, DirectX::XM_2PI);
            if (std::abs(std::abs(turnDelta) - DirectX::XM_PI) < 0.001f)
            {
                turnDelta = DirectX::XM_PI * m_LastTurnSign;
            }
            else if (std::abs(turnDelta) > 0.001f)
            {
                m_LastTurnSign = (turnDelta > 0.0f) ? 1.0f : -1.0f;
            }
            movementYaw = previousYaw + std::clamp(turnDelta, -maxTurn, maxTurn);
            direction = Vector3(-std::sin(movementYaw), 0.0f, -std::cos(movementYaw));
            const float turnAmount = std::min(std::abs(turnDelta) / DirectX::XM_PIDIV2, 1.0f);
            speedScale = 1.0f - (1.0f - groundSpeed.MinimumTurnSpeedScale) * turnAmount;
        }
        float facingDelta = std::remainder(movementYaw - rotation.y, DirectX::XM_2PI);
        if (std::abs(std::abs(facingDelta) - DirectX::XM_PI) < 0.001f)
        {
            facingDelta = DirectX::XM_PI * m_LastTurnSign;
        }
        // 2D の軸上では途中の向きでカメラ正面・背面を向かないよう、軸の方向へ即座にそろえる。
        rotation.y = isAxisConstrained ? movementYaw : rotation.y + std::clamp(facingDelta, -maxTurn * 2.0f, maxTurn * 2.0f);
        m_Character.GetTransform().SetRotation(rotation);
        if (movement.IsGrounded() && isAxisConstrained)
        {
            const float remainingYaw = std::remainder(targetYaw - rotation.y, DirectX::XM_2PI);
            speedScale = std::max(std::cos(remainingYaw), 0.0f);
        }
        isLocomotionVelocity = true;
        m_LocomotionSpeed = StepLocomotionSpeed(m_LocomotionSpeed, speed, groundSpeed, deltaTime);
        m_LocomotionDeceleration = groundSpeed.Deceleration;
        m_LocomotionDirection = direction;
        velocity = direction * m_LocomotionSpeed * speedScale;
        m_PreviousMoveDirection = direction;
    }
    else
    {
        m_PreviousMoveDirection = Vector3::Zero;
        // Actionのない通常状態で入力を放したときだけ、最後の歩法の Deceleration で滑って止まる。0 は即座に止まる。
        if (!IsExclusive(m_ActionState) && m_LocomotionDeceleration > 0.0f)
        {
            isLocomotionVelocity = true;
            m_LocomotionSpeed = std::max(m_LocomotionSpeed - m_LocomotionDeceleration * deltaTime, 0.0f);
            velocity = m_LocomotionDirection * m_LocomotionSpeed;
        }
    }
    if (!isLocomotionVelocity)
    {
        // Action・停止の速さを引き継ぐ。通常移動へ戻ったときは、この速さから加減速する。
        m_LocomotionSpeed = GetHorizontalSpeed(velocity);
    }
    movement.Update(
        m_Character.GetTransform(),
        stageCollision,
        velocity,
        movementInput.IsJumpRequested,
        deltaTime,
        m_IsDoubleJumpRequested ? std::optional<float>(m_Character.m_ActionSettings.DoubleJump.JumpVelocity) : std::nullopt,
        canFallOffLedge,
        isRailAlignRequested,
        std::nullopt,
        m_JumpGraceRemainingSeconds > 0.0f);
    m_IsDoubleJumpRequested = false;
    if (movement.IsGrounded())
    {
        m_HasUsedDoubleJump = false;
        m_HasUsedAirDash = false;
        m_AirAttackHopScale = 1.0f;
    }
    // 着地前に押した跳躍の先行入力は、着地した更新の終了判定（TryConsumeBufferedAction）で始まる。
    if (movement.HasJumpedThisFrame())
    {
        m_BufferedAction.reset();
    }
}

bool LucianActionController::UpdateLocomotionState(float deltaTime, const MovementInput& movementInput)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();

    if (IsExclusive(m_ActionState))
    {
        m_CombatIdleSeconds = 0.0f;
        if (m_ActionState == ActionState::AirHeavyAttack)
        {
            UpdateAirHeavyAttack();
            return false;
        }
        else if (m_ActionState == ActionState::AirAttack)
        {
            if (!LandAirAttack(movementInput.Direction)) return false;
        }
        else if (m_ActionState == ActionState::PodHold)
        {
            if (!LandPodHold()) return false;
        }
        else if (m_ActionState == ActionState::JustEvadeAttack)
        {
            return false;
        }
        else if (m_ActionState == ActionState::AirDashForward || m_ActionState == ActionState::AirDashBackward)
        {
            if (!movement.IsGrounded()) return false;
            if (movementInput.HasMoveInput)
            {
                m_HasRunIntent = true;
            }
            FinishAction();
        }
        else
        {
            if (movement.IsGrounded()) return false;

            FinishAction();
        }
    }
    // 空中ジャンプも DidJumpThisFrame を立てる。二段ジャンプは BeginAction で開始済みなので、地上ジャンプとして再開しない。
    const bool isGroundJumpStarted = movement.HasJumpedThisFrame() && !movement.HasDoubleJumpedThisFrame();
    const Animation currentAnimation = m_Character.m_AnimationController.GetAnimationState();
    const Animation idle = m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle;
    // 止まる演出（RunToStop）を挟む三つの場合。どれも移動入力がないときだけ使う（下の選択を参照）。
    // ・走行から放した：放す途中で浅い傾き（Walk）を数フレーム通っても、猶予が残っていれば止まる演出にする。
    //   Jog からは入らない。素材は全速の走行用で、出だしが Jog より速く、止まるときに逆に加速して見えるため。
    // ・方向を放して終わった前方回避：UpdateDash が m_IsRunToStopRequested を立てて終わる。
    // ・再生中の RunToStop：最後まで続ける。移動入力が入れば通常の選択に戻り、そこで取り消される。
    const bool isReleasedFromRun = m_RunToStopGraceSeconds > 0.0f &&
        (currentAnimation == Animation::Run || currentAnimation == Animation::Walk);
    const bool isDashStopping = m_IsRunToStopRequested && currentAnimation == Animation::DashForward;
    const bool isStopPlaying = currentAnimation == Animation::RunToStop && !IsPhaseFinished();
    Animation nextAnimation = Animation::Jog;
    if (!movementInput.HasMoveInput)
    {
        nextAnimation = idle;
    }
    else if (movementInput.IsWalkRequested && !m_HasRunIntent)
    {
        nextAnimation = Animation::Walk;
    }
    else if (movementInput.IsRunRequested || m_HasRunIntent)
    {
        nextAnimation = Animation::Run;
    }
    if (movement.HasJumpedThisFrame())
    {
        nextAnimation = Animation::JumpStart;
    }
    else if (!movement.IsGrounded())
    {
        nextAnimation = (currentAnimation == Animation::JumpStart && !IsPhaseFinished()) ? Animation::JumpStart : Animation::AirIdle;
    }
    else if (movement.HasLandedThisFrame())
    {
        nextAnimation = Animation::Land;
    }
    else if (!movementInput.HasMoveInput && currentAnimation == Animation::Land && !IsPhaseFinished())
    {
        nextAnimation = Animation::Land;
    }
    // 止まる演出の間の Actionの入力（攻撃・回避など）は、通常状態の規則でそのまま始まる。
    else if (!movementInput.HasMoveInput && (isReleasedFromRun || isDashStopping || isStopPlaying))
    {
        nextAnimation = Animation::RunToStop;
    }
    m_IsRunToStopRequested = false;
    // shortcut: 猶予は固定の 0.25 秒。放し方で入らないことが続くなら設定へ出す。
    constexpr float kRunToStopGraceSeconds = 0.25f;
    if (movementInput.HasMoveInput && movement.IsGrounded() && nextAnimation == Animation::Run)
    {
        m_RunToStopGraceSeconds = kRunToStopGraceSeconds;
    }
    else
    {
        m_RunToStopGraceSeconds = std::max(m_RunToStopGraceSeconds - deltaTime, 0.0f);
    }
    // 戦闘待機を連続して再生した時間だけを数え、走行・空中・着地中は収刀しない。
    if (nextAnimation == Animation::CombatIdle)
    {
        m_CombatIdleSeconds = (currentAnimation == Animation::CombatIdle) ? m_CombatIdleSeconds + deltaTime : 0.0f;
        if (m_CombatIdleSeconds >= m_Character.m_ActionSettings.CombatIdle.TimeoutSeconds)
        {
            m_Character.SetMode(Mode::Normal);
            nextAnimation = Animation::Idle;
        }
    }
    else
    {
        m_CombatIdleSeconds = 0.0f;
    }
    // 次のAnimationに対応するActionのPhase。跳躍・着地はAction時計を持つため、開始位置もこのPhaseで決める。
    const LucianActionPhaseSettings* nextPhaseSettings = m_Character.m_ActionSettings.FindAnimationPhase(nextAnimation);
    if (nextAnimation == Animation::JumpStart && m_ActionState == ActionState::DoubleJump && !isGroundJumpStarted)
    {
        if (const LucianActionPhaseSettings* phase = m_Character.m_ActionSettings.DoubleJump.FindPhase(LucianPhase::Main))
        {
            nextPhaseSettings = phase;
        }
    }
    if (nextPhaseSettings)
    {
        m_Character.m_Playbacks[static_cast<std::size_t>(nextAnimation)] = nextPhaseSettings->Playback;
    }
    // 走行・Jog から止まる演出へ入るときは、今振り出している足に合う方（元か左右鏡像）を選んでから始める。
    if (nextAnimation == Animation::RunToStop &&
        (currentAnimation == Animation::Run || currentAnimation == Animation::Jog || currentAnimation == Animation::Walk))
    {
        m_Character.m_AnimationController.SelectClipBySwingFoot(Animation::RunToStop);
    }
    bool isAnimationStarted = false;
    // 着地直後の再跳躍も別のAction。同じ素材でも、二段ジャンプの時間と設定を引き継がない。
    if (isGroundJumpStarted && currentAnimation == nextAnimation)
    {
        isAnimationStarted = m_Character.m_AnimationController.PlayAnimationImmediately(nextAnimation);
    }
    else
    {
        isAnimationStarted = m_Character.m_AnimationController.TransitionTo(nextAnimation, MakeAnimationTransition(nextAnimation, nextPhaseSettings));
    }
    if (isAnimationStarted && (currentAnimation != nextAnimation || isGroundJumpStarted))
    {
        m_ActionPhase = ActionPhase::Main;
        m_PhaseElapsedSeconds = 0.0f;
        m_PreviousPhaseSeconds = 0.0f;
        // 止まる演出の素材の移動は、開始時の向きを基準に Actor へ渡す（UpdateRootMotionRotationAndVelocity）。
        // 走行転向は BeginRunTurn → ResetForActionStart で同じ値を取る。
        if (nextAnimation == Animation::RunToStop)
        {
            // ===== 特例：止まる演出の「姿勢が先に止まり、体が少し滑ってから止まる」 =====
            // 素材（DX11_Lucian_SF_Run_To_Stop）の腰は、姿勢が止まる前にほぼ止まっていて、そのままでは釘付けのように見える。
            // 前方回避から入ると、以前は先行表示の分だけ姿勢が移動より先に進み、偶然この滑りが出ていた。
            // それを設定（actions.RunToStop.rootMotionDelaySeconds）として明示し、走行から入ったときにも同じ滑りを出す。
            // 素材の移動を姿勢の後ろに作り直せば、この特例は要らなくなる。
            // 経緯と調整方法：docs/トラブルシューティング/root-motion-run-to-stop.md「姿勢が止まってから体が滑る」。
            m_Character.m_AnimationController.SetRootMotionDelaySeconds(m_Character.m_ActionSettings.RunToStop.RootMotionDelaySeconds);
            // 前方回避から先行表示していた分は、すでに再生済み。Phaseの時計も Action時計の位置から数え、
            // 停止位置で待つ長さを走行から入ったときと同じにする（走行からは 0 秒から）。
            if (nextPhaseSettings)
            {
                const LucianAnimationController& animationController = m_Character.m_AnimationController;
                m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = std::max(0.0f,
                    (animationController.GetClipRatio() - nextPhaseSettings->Playback.StartClipRatio) * animationController.GetFullClipSeconds(nextAnimation));
            }
            m_ActionStartYaw = m_Character.GetTransform().GetRotation().y;
            // 走行・Jog（放す途中の Walk も）から入るときは、混合の間を今の速さで運ぶ。
            // 前方回避からは回避自身が出だしの速さまで減速済みで、先行表示も済んでいるため運ばない。
            m_IsRunToStopCarrying = currentAnimation == Animation::Run || currentAnimation == Animation::Jog ||
                currentAnimation == Animation::Walk;
            m_RunToStopCarrySpeed = m_LocomotionSpeed;
            m_RunToStopCarryDirection = m_LocomotionDirection;
            m_RunToStopCarryDirection.y = 0.0f;
            if (!HasDirection(m_RunToStopCarryDirection))
            {
                m_RunToStopCarryDirection = Vector3::TransformNormal(Vector3::Forward, DirectX::SimpleMath::Matrix::CreateRotationY(m_ActionStartYaw));
            }
            m_RunToStopCarryDirection.Normalize();
        }
    }
    // Action終了時の切替では今回の移動方向がまだない。回避から引き継いだ走行方向を保持する。
    if (nextAnimation == Animation::Run && movementInput.HasMoveInput && movement.IsGrounded() &&
        HasDirection(m_PreviousMoveDirection))
    {
        m_PreviousRunDirection = m_PreviousMoveDirection;
        m_PreviousRunDirection.Normalize();
        m_RunDirectionMemorySeconds = m_Character.m_ActionSettings.Run.DirectionMemorySeconds;
    }
    else if (!movement.IsGrounded())
    {
        m_RunDirectionMemorySeconds = 0.0f;
    }
    // 待機と移動・ジャンプを記録する。CombatIdle は移動を妨げない。
    const bool isPlayingDoubleJump = m_ActionState == ActionState::DoubleJump && nextAnimation == Animation::JumpStart && !isGroundJumpStarted;
    if (isAnimationStarted && !isPlayingDoubleJump)
    {
        m_ActionState = ActionState::Locomotion;
        if (nextAnimation == Animation::JumpStart)
        {
            m_ActionState = ActionState::JumpStart;
        }
        else if (nextAnimation == Animation::AirIdle)
        {
            m_ActionState = ActionState::Airborne;
        }
        else if (nextAnimation == Animation::Land)
        {
            m_ActionState = ActionState::Landing;
        }
        else if (nextAnimation == Animation::CombatIdle)
        {
            m_ActionState = ActionState::CombatIdle;
        }
    }
    const bool isStarted = isAnimationStarted && (currentAnimation != nextAnimation || isGroundJumpStarted);
    if (isStarted)
    {
        const bool isKeepingRunCameraShot = (nextAnimation == Animation::Run);
        BeginActionEvents(true, isKeepingRunCameraShot);
    }
    return isStarted;
}
