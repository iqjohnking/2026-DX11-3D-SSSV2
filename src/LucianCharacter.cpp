#include "LucianCharacter.h"

#include "ResourceManager.h"
#include "Renderer.h"
#include "ShaderSlots.h"
#include "InputActions.h"
#include "CollisionSystem.h"
#include "GameObjectCollection.h"
#include <algorithm>
#include <cmath>

namespace
{
    //constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx";
    constexpr const char* kAreaMaskPath = "assets/model/DrHeart_Lucian_SF/TEX_Body--mask_1face0body.png";
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_UV.png";

    // ===== アクション種別の判定と移動距離の補助計算 =====
    using Action = LucianCharacter::ActionState;
    using AnimationState = LucianAnimationController::State;

    AnimationState GetActionAnimation(Action action)
    {
        switch (action)
        {
        case Action::RunTurn180: return AnimationState::RunTurn180;
        case Action::DashForward: return AnimationState::DashForward;
        case Action::DashBackward: return AnimationState::DashBackward;
        case Action::AttackA: return AnimationState::AttackA;
        case Action::AttackARecovery: return AnimationState::AttackARecovery;
        case Action::AttackB: return AnimationState::AttackB;
        case Action::AttackBRecovery: return AnimationState::AttackBRecovery;
        case Action::AttackC: return AnimationState::AttackC;
        default: return AnimationState::Count;
        }
    }

    constexpr float kDashRunDirectionDot = 0.70710678f;

    bool IsExclusiveAction(Action action)
    {
        return GetActionAnimation(action) != AnimationState::Count;
    }

    bool IsRecovery(Action action)
    {
        return action == Action::AttackARecovery || action == Action::AttackBRecovery;
    }

    bool IsDash(Action action)
    {
        return action == Action::DashForward || action == Action::DashBackward;
    }

    // 加速・定速・減速の面積から距離を求め、フレーム幅で移動量が変わらないようにする。
    float DashDistanceAt(float seconds, const LucianActionSettings& settings)
    {
        const float time = std::clamp(seconds, 0.0f, settings.DurationSeconds);
        if (settings.AccelerationSeconds > 0.0f && time < settings.AccelerationSeconds)
            return settings.MaxSpeed * time * time / (2.0f * settings.AccelerationSeconds);
        const float decelerationStart = settings.DurationSeconds - settings.DecelerationSeconds;
        const float steadyDistance = time - settings.AccelerationSeconds * 0.5f;
        if (settings.DecelerationSeconds <= 0.0f || time <= decelerationStart)
            return settings.MaxSpeed * steadyDistance;
        const float decelerationTime = time - decelerationStart;
        return settings.MaxSpeed * (decelerationStart - settings.AccelerationSeconds * 0.5f +
            decelerationTime - decelerationTime * decelerationTime / (2.0f * settings.DecelerationSeconds));
    }

    float AttackDistanceAt(float normalizedTime, const LucianActionSettings& settings)
    {
        const float progress = std::clamp((normalizedTime - settings.MoveStartNormalizedTime) /
            (settings.MoveEndNormalizedTime - settings.MoveStartNormalizedTime), 0.0f, 1.0f);
        return settings.ForwardDistance * progress;
    }
}

// ===== 初期化・設定・フレーム更新 =====
LucianCharacter::LucianCharacter(int maxHealth, GameObjectCollection& objects, CollisionSystem& collision)
    : PlayableCharacterBase(maxHealth), m_Objects(objects), m_Collision(collision)
{
    m_Appearance.Outline.Enabled = true;
    GetMovement().SetSettings({m_Actions.Gravity, m_Actions.JumpStart.JumpVelocity});
}

bool LucianCharacter::Initialize(std::string& error)
{
    if (!SetActions(m_Actions))
    {
        error = "Lucian action settings are invalid.";
        return false;
    }
    const auto resources = ResourceManager::GetInstance();
    auto model = resources->LoadSkinnedModel(kModelPath, error);
    if (!model) return false;
    auto shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!shader || !m_SkinningPalette.Initialize(error)) return false;
    auto areaMask = resources->LoadTexture(kAreaMaskPath, error, TextureSamplingMode::Raw);
    if (!areaMask) return false;
    auto faceSDF = resources->LoadTexture(kFaceSDFPath, error, TextureSamplingMode::Raw);
    if (!faceSDF) return false;
    const int headNode = model->GetSkeleton().FindNodeIndex("Head");
    if (headNode < 0)
    {
        error = "Lucian skeleton is missing the Head node required for Face SDF.";
        return false;
    }
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_AreaMaskTexture = std::move(areaMask);
    m_FaceSDFTexture = std::move(faceSDF);
    m_HeadNodeIndex = headNode;
    if (!m_Animation.Initialize(kModelPath, m_Model->GetSkeleton(), m_Actions, error)) return false;
    if (!m_Sword.Initialize(m_Model->GetSkeleton(), error) || !m_Drone.Initialize(error)) return false;
    GetMovement().SetLocalBounds(m_Model->GetLocalBounds());
    const auto stageCollision = m_Collision.CollectStageCollision();
    GetMovement().Update(GetTransform(), stageCollision, DirectX::SimpleMath::Vector3::Zero, false, 0.0f);
    Collider body;
    body.type = ColliderType::Capsule;
    body.kind = ColliderKind::Body;
    body.capsule = GetMovement().GetCapsule();
    m_BodyColliderId = AddCollider(std::move(body)).GetId();
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
    UpdateWeapons(0.0f);
    return true;
}

void LucianCharacter::SetTransform(const Transform& transform)
{
    m_BufferedAction.reset();
    ObjectBase::SetTransform(transform);
    if (!m_Model)
        return;
    // 無効化中の編集でも Body と装備の座標を古いままにしない。
    const auto stageCollision = m_Collision.CollectStageCollision();
    GetMovement().Update(GetTransform(), stageCollision,
        DirectX::SimpleMath::Vector3::Zero, false, 0.0f);
    if (auto* body = FindCollider(m_BodyColliderId))
        body->capsule = GetMovement().GetCapsule();
    // 編集前の IK 結果へ重ねて補正せず、同じ再生時刻の姿勢から作り直す。
    m_Animation.Update(0.0f);
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
    UpdateWeapons(0.0f);
}

void LucianCharacter::Update(float deltaTime)
{
    if (!IsAlive())
    {
        UpdateDeathPresentation(deltaTime);
        return;
    }
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f)
        return;

    UpdateActionInput(deltaTime);
    UpdateActionState(deltaTime);
    const auto stageCollision = m_Collision.CollectStageCollision();
    const bool wasTurningFromRun = m_Animation.GetState() == AnimationState::RunTurn180;
    const auto worldBeforeLocomotion = wasTurningFromRun ? GetTransform().GetWorldMatrix() :
        DirectX::SimpleMath::Matrix::Identity;
    // 転向と前進する攻撃は、当フレームの再生進捗を地形解算へ渡す。
    const auto* attackMovement = GetAttackMovementSettings();
    const bool sampleBeforeMovement = m_ActionState == ActionState::RunTurn180 ||
        (attackMovement && attackMovement->ForwardDistance > 0.0f);
    const float previousNormalizedTime = m_Animation.GetNormalizedTime();
    if (sampleBeforeMovement) m_Animation.Update(deltaTime);
    const float attackMoveDistance = sampleBeforeMovement && attackMovement ?
        AttackDistanceAt(m_Animation.GetNormalizedTime(), *attackMovement) -
        AttackDistanceAt(previousNormalizedTime, *attackMovement) : 0.0f;
    UpdateLocomotion(deltaTime, stageCollision, attackMoveDistance);
    if (wasTurningFromRun && m_Animation.GetState() != AnimationState::RunTurn180)
        m_Animation.RebaseBlendSource(worldBeforeLocomotion * GetTransform().GetWorldMatrix().Invert());
    if (!sampleBeforeMovement) m_Animation.Update(deltaTime);
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
    UpdateAnimationEvents();
    UpdateWeapons(deltaTime);
    UpdateSwordCollider();
    m_Drone.UpdateShooting(m_Objects, deltaTime);
}

bool LucianCharacter::SetActions(const LucianActions& actions)
{
    const auto isValidValue = [](float value) { return std::isfinite(value) && value >= 0.0f; };
    if (!std::isfinite(actions.Gravity) || actions.Gravity > 0.0f) return false;
    for (std::size_t index = 0; index < LucianAnimationController::kStateCount; ++index)
    {
        const auto state = static_cast<LucianAnimationController::State>(index);
        const auto& action = *actions.Find(state);
        if (action.AnimationFile.empty() || !std::isfinite(action.PlaybackSpeed) || action.PlaybackSpeed <= 0.0f ||
            !isValidValue(action.BlendSeconds) || !isValidValue(action.FootIKDownwardReach) ||
            !std::isfinite(action.ModelYawOffsetDegrees) || !isValidValue(action.StartSpeed) ||
            !isValidValue(action.MaxSpeed) || action.StartSpeed > action.MaxSpeed ||
            !isValidValue(action.Acceleration) || !isValidValue(action.Deceleration) ||
            !isValidValue(action.TurnDegreesPerSecond) || !isValidValue(action.DurationSeconds) ||
            !isValidValue(action.AccelerationSeconds) || !isValidValue(action.DecelerationSeconds) ||
            !isValidValue(action.ForwardDistance) || !std::isfinite(action.MoveStartNormalizedTime) ||
            !std::isfinite(action.MoveEndNormalizedTime) || action.MoveStartNormalizedTime < 0.0f ||
            action.MoveStartNormalizedTime >= action.MoveEndNormalizedTime || action.MoveEndNormalizedTime > 1.0f ||
            !isValidValue(action.TimeoutSeconds) || !isValidValue(action.DirectionMemorySeconds) ||
            !std::isfinite(action.DirectionDot) || action.DirectionDot < -1.0f || action.DirectionDot > 1.0f ||
            !isValidValue(action.TurnSeconds) || !isValidValue(action.ComboInputLeadSeconds) ||
            !std::isfinite(action.ComboGate) || action.ComboGate < 0.0f || action.ComboGate > 1.0f ||
            !isValidValue(action.MaxSeconds) || !isValidValue(action.MoveCancelTailSeconds) ||
            action.MoveCancelTailSeconds > action.MaxSeconds || !isValidValue(action.JumpVelocity) || !isValidValue(action.InputBufferSeconds))
            return false;
        if ((state == LucianAnimationController::State::DashForward || state == LucianAnimationController::State::DashBackward) &&
            (action.DurationSeconds <= 0.0f || action.AccelerationSeconds + action.DecelerationSeconds > action.DurationSeconds))
            return false;
        if (m_Animation.HasState(state) && action.AnimationFile != m_Actions.Find(state)->AnimationFile)
            return false;
    }
    m_Actions = actions;
    GetMovement().SetSettings({m_Actions.Gravity, m_Actions.JumpStart.JumpVelocity});
    m_Animation.RefreshPlaybackSettings();
    return true;
}
// ===== 操作モード・入力・アクション予約 =====
void LucianCharacter::SetMode(Mode mode)
{
    m_Mode = mode;
    // 戦闘入力の再要求でも待機時間を数え直す。移動・跳躍ではモードを変更しない。
    m_CombatIdleSeconds = 0.0f;
}

// 入力 → 攻撃要求・先行入力 → 開始判定 → 開始 → 連段・後隙の更新。
void LucianCharacter::UpdateActionInput(float deltaTime)
{
    m_RunDirectionMemorySeconds = std::max(m_RunDirectionMemorySeconds - deltaTime, 0.0f);
    if (!IsInputEnabled())
    {
        m_BufferedAction.reset();
        UpdateSelfDestructInput(false, false, deltaTime);
        return;
    }
    // 前フレームまでの要求だけを実時間で減らし、新しい入力の時間は入槽時から数える。
    if (m_BufferedAction && m_BufferedAction->RemainingSeconds)
    {
        *m_BufferedAction->RemainingSeconds = std::max(*m_BufferedAction->RemainingSeconds - deltaTime, 0.0f);
        if (*m_BufferedAction->RemainingSeconds <= 0.0f) m_BufferedAction.reset();
    }
    const auto input = InputActions::GetInstance();
    const auto direction = GetMoveDirection();
    const bool moving = direction.LengthSquared() > 1.0e-6f;
    if (input->IsPressed(InputAction::Dash))
    {
        const auto target = moving ? ActionState::DashForward : ActionState::DashBackward;
        if (TryStartAction(target, direction) == ActionResult::Rejected)
            QueueBufferedAction(target, direction);
    }
    // 閃避、ジャンプ、転向、攻撃の順。同時押しで二つの行動を開始しない。
    const bool jumpPending = GetMovement().IsGrounded() && input->IsPressed(InputAction::Jump) &&
        (!IsExclusiveAction(m_ActionState) || IsRecovery(m_ActionState));
    if (jumpPending && IsRecovery(m_ActionState)) FinishAction();
    if (!jumpPending && moving && !input->IsDown(InputAction::Walk))
        TryStartAction(ActionState::RunTurn180, direction);
    if (input->IsPressed(InputAction::LightAttack))
    {
        if (jumpPending) SetMode(Mode::Combat);
        else AttackWithSword();
    }
    if (input->IsPressed(InputAction::HeavyAttack))
    {
        SetMode(Mode::Combat);
        TryStartAction(ActionState::HeavyAttackCharge, direction);
    }
    if (input->IsReleased(InputAction::HeavyAttack))
        TryStartAction(ActionState::HeavyAttack, direction);

    // 二段ジャンプと掴みの優先順位は、実際の空中行動を実装する時に決める。
    if (!GetMovement().IsGrounded())
    {
        if (input->IsPressed(InputAction::Jump))
        {
            if (TryStartAction(ActionState::DoubleJump, direction) != ActionResult::Started)
                QueueBufferedAction(ActionState::JumpStart, direction);
        }
        else if (input->IsDown(InputAction::Jump))
            TryStartAction(ActionState::PodGrab, direction);
    }
    if ((m_ActionState == ActionState::PodGrab || m_ActionState == ActionState::PodHold) &&
        input->IsPressed(InputAction::PodRelease))
        TryStartAction(ActionState::PodRelease, direction);
    if (input->IsPressed(InputAction::PodFireToggle))
        m_Drone.TryToggleContinuousFire();
    if (input->IsPressed(InputAction::PodProgram))
        m_Drone.TryFireProgram(m_Objects);
    if (input->IsPressed(InputAction::Interact))
        TryInteract();
    // Q + 矢印では対象切替を優先し、同じフレームで解除しない。
    if (input->IsPressed(InputAction::LockTargetPrevious))
        TryChangeLockOnTarget(false);
    else if (input->IsPressed(InputAction::LockTargetNext))
        TryChangeLockOnTarget(true);
    else if (input->IsPressed(InputAction::LockOn))
        TryToggleLockOn();
    UpdateSelfDestructInput(input->IsDown(InputAction::SelfDestruct),
        input->IsReleased(InputAction::SelfDestruct), deltaTime);
}

void LucianCharacter::AttackWithSword()
{
    if (!IsAlive() || !IsInputEnabled()) return;
    SetMode(Mode::Combat);
    QueueAttackInput(GetMoveDirection());
}

void LucianCharacter::QueueAttackInput(const DirectX::SimpleMath::Vector3& direction)
{
    if (!IsAlive() || !IsInputEnabled() || !GetMovement().IsGrounded() ||
        (m_BufferedAction && !m_BufferedAction->RemainingSeconds)) return;
    if (!IsExclusiveAction(m_ActionState))
    {
        TryStartAction(ActionState::AttackA, direction);
        return;
    }
    const auto target = m_ActionState == ActionState::AttackA || m_ActionState == ActionState::AttackARecovery ?
        ActionState::AttackB : ActionState::AttackC;
    if (m_ActionState != ActionState::AttackA && m_ActionState != ActionState::AttackB && !IsRecovery(m_ActionState))
        return;
    if (IsRecovery(m_ActionState) || IsAttackComboReady())
    {
        TryStartAction(target, direction);
        return;
    }
    QueueBufferedAction(target, direction);
}

void LucianCharacter::QueueBufferedAction(ActionState target, const DirectX::SimpleMath::Vector3& direction)
{
    if (!IsAlive() || !IsInputEnabled() || !std::isfinite(direction.x) ||
        !std::isfinite(direction.y) || !std::isfinite(direction.z)) return;
    std::optional<float> remainingSeconds;
    BufferPriority priority = BufferPriority::Jump;
    // 入槽条件・有効時間・優先順位をまとめる。同順位の後入力は方向も時間も更新しない。
    switch (target)
    {
    case ActionState::AttackB:
    case ActionState::AttackC:
    {
        if (!GetMovement().IsGrounded() ||
            (target == ActionState::AttackB ? m_ActionState != ActionState::AttackA :
                m_ActionState != ActionState::AttackB)) return;
        const auto& settings = *GetAttackMovementSettings();
        const float remaining = (settings.ComboGate - m_Animation.GetNormalizedTime()) *
            m_Animation.GetDurationSeconds(GetActionAnimation(m_ActionState));
        if (remaining <= 0.0f || remaining > settings.ComboInputLeadSeconds) return;
        priority = BufferPriority::Attack;
        // 攻撃は門檻か行動解除まで保持する。秒数では失効させない。
        break;
    }
    case ActionState::DashForward:
    case ActionState::DashBackward:
        if (!GetMovement().IsGrounded() || !IsExclusiveAction(m_ActionState) ||
            (target == ActionState::DashForward && direction.x * direction.x + direction.z * direction.z <= 1.0e-6f)) return;
        remainingSeconds = target == ActionState::DashForward ?
            m_Actions.DashForward.InputBufferSeconds : m_Actions.DashBackward.InputBufferSeconds;
        priority = BufferPriority::Dodge;
        break;
    case ActionState::JumpStart:
        if (GetMovement().IsGrounded() || GetMovement().GetVerticalVelocity() > 0.0f) return;
        remainingSeconds = m_Actions.JumpStart.InputBufferSeconds;
        priority = BufferPriority::Jump;
        break;
    default:
        return;
    }
    const auto animation = target == ActionState::JumpStart ? AnimationState::JumpStart : GetActionAnimation(target);
    if (!m_Animation.HasState(animation) || (remainingSeconds && *remainingSeconds <= 0.0f)) return;
    if (m_BufferedAction && m_BufferedAction->Priority >= priority) return;
    m_BufferedAction = BufferedAction{target, direction, remainingSeconds, priority};
}

bool LucianCharacter::TryConsumeBufferedAction()
{
    if (!m_BufferedAction || !m_BufferedAction->RemainingSeconds || !IsDash(m_BufferedAction->Target) ||
        !IsAlive() || !IsInputEnabled() || !GetMovement().IsGrounded()) return false;
    // 閃避だけを消費する。ジャンプは地形解算後の接地結果で消費する。
    bool canCancel = IsRecovery(m_ActionState) && !IsMovementLocked();
    switch (m_ActionState)
    {
    case ActionState::RunTurn180:
    case ActionState::AttackA:
    case ActionState::AttackB:
        canCancel = m_Animation.HasFinished();
        break;
    case ActionState::DashForward:
    case ActionState::DashBackward:
        canCancel = m_ActionElapsedSeconds >= m_Actions.Find(GetActionAnimation(m_ActionState))->DurationSeconds;
        break;
    case ActionState::AttackC:
        canCancel = GetActionPlaybackSeconds() >= std::min(
            m_Animation.GetDurationSeconds(AnimationState::AttackC), m_Actions.AttackC.MaxSeconds);
        break;
    default:
        break;
    }
    if (!canCancel) return false;
    const auto buffered = *m_BufferedAction;
    return BeginAction(buffered.Target, buffered.Direction);
}

// ===== アクション開始条件・実行中の遷移・連段・終了 =====
LucianCharacter::ActionResult LucianCharacter::TryStartAction(ActionState action,
    const DirectX::SimpleMath::Vector3& direction)
{
    if (!IsAlive() || !IsInputEnabled())
        return ActionResult::Rejected;
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z))
        return ActionResult::Rejected;
    const bool freeAction = m_ActionState == ActionState::Locomotion ||
        m_ActionState == ActionState::CombatIdle || m_ActionState == ActionState::Landing;
    switch (action)
    {
    case ActionState::CombatIdle:
        if (!GetMovement().IsGrounded() ||
            (m_ActionState != ActionState::Locomotion && m_ActionState != ActionState::CombatIdle) ||
            !m_Animation.TransitionTo(LucianAnimationController::State::CombatIdle))
            return ActionResult::Rejected;
        SetMode(Mode::Combat);
        m_ActionState = ActionState::CombatIdle;
        return ActionResult::Started;
    case ActionState::RunTurn180:
    {
        auto next = direction;
        next.y = 0.0f;
        if (!GetMovement().IsGrounded() || !freeAction || m_RunDirectionMemorySeconds <= 0.0f ||
            next.LengthSquared() <= 1.0e-6f)
            return ActionResult::Rejected;
        next.Normalize();
        if (m_PreviousRunDirection.Dot(next) > m_Actions.RunTurn180.DirectionDot) return ActionResult::Rejected;
        break;
    }
    case ActionState::DashForward:
    case ActionState::DashBackward:
        if (!GetMovement().IsGrounded() || !freeAction ||
            (action == ActionState::DashForward && direction.x * direction.x + direction.z * direction.z <= 1.0e-6f))
            return ActionResult::Rejected;
        break;
    case ActionState::AttackA:
        if (!GetMovement().IsGrounded() || !freeAction) return ActionResult::Rejected;
        break;
    case ActionState::AttackARecovery:
        if (!GetMovement().IsGrounded() || m_ActionState != ActionState::AttackA || !m_Animation.HasFinished())
            return ActionResult::Rejected;
        break;
    case ActionState::AttackB:
        if (!GetMovement().IsGrounded() ||
            (m_ActionState != ActionState::AttackARecovery &&
             !(m_ActionState == ActionState::AttackA && IsAttackComboReady())))
            return ActionResult::Rejected;
        break;
    case ActionState::AttackBRecovery:
        if (!GetMovement().IsGrounded() || m_ActionState != ActionState::AttackB || !m_Animation.HasFinished())
            return ActionResult::Rejected;
        break;
    case ActionState::AttackC:
        if (!GetMovement().IsGrounded() ||
            (m_ActionState != ActionState::AttackBRecovery &&
             !(m_ActionState == ActionState::AttackB && IsAttackComboReady())))
            return ActionResult::Rejected;
        break;
    case ActionState::HeavyAttackCharge:
    case ActionState::HeavyAttack:
        // 未実装。長押し時間と解放時の攻撃。専用素材の確定後にアニメーションへ接続する。
        return ActionResult::NotImplemented;
    case ActionState::DoubleJump:
        // 未実装。空中で一度だけ垂直速度を更新し、着地時に使用回数を戻す。
        return ActionResult::NotImplemented;
    case ActionState::PodGrab:
    case ActionState::PodHold:
    case ActionState::PodRelease:
        // 未実装。Pod の姿勢へ掴む位置を合わせ、解放後は通常の落下へ戻す。
        // Pod による推進ジャンプは追加しない。
        return ActionResult::NotImplemented;
    case ActionState::SelfDestruct:
        // 未実装。長押し成立後の演出。体力による死亡とは別の行動として扱う。
        return ActionResult::NotImplemented;
    default:
        return ActionResult::Rejected;
    }
    return BeginAction(action, direction) ? ActionResult::Started : ActionResult::Rejected;
}

bool LucianCharacter::BeginAction(ActionState action, const DirectX::SimpleMath::Vector3& direction)
{
    using namespace DirectX::SimpleMath;
    const auto state = GetActionAnimation(action);
    if (!m_Animation.HasState(state)) return false;
    const bool started = m_Animation.GetState() == state ? m_Animation.PlayStateImmediately(state) :
        m_Animation.TransitionTo(state);
    if (!started) return false;
    m_ActionState = action;
    m_ActionElapsedSeconds = 0.0f;
    m_BufferedAction.reset();
    m_RunDirectionMemorySeconds = 0.0f;
    m_AttackTurnProgress = 1.0f;
    m_ActionStartYaw = GetTransform().GetRotation().y;
    Vector3 horizontal = direction;
    horizontal.y = 0.0f;
    if (horizontal.LengthSquared() > 1.0e-6f) horizontal.Normalize();
    if (action == ActionState::DashForward)
    {
        m_DashDirection = horizontal;
        auto rotation = GetTransform().GetRotation();
        rotation.y = std::atan2(-horizontal.x, -horizontal.z);
        GetTransform().SetRotation(rotation);
    }
    else if (action == ActionState::DashBackward)
        m_DashDirection = Vector3::TransformNormal(Vector3::Backward, Matrix::CreateRotationY(m_ActionStartYaw));
    if (action == ActionState::AttackA || action == ActionState::AttackB || action == ActionState::AttackC)
    {
        // A は現在の前方、B/C は接続入力の方向。押しっぱなしの移動入力では変更しない。
        m_AttackMoveDirection = action != ActionState::AttackA && horizontal.LengthSquared() > 1.0e-6f ?
            horizontal : Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
        SetMode(Mode::Combat);
        m_Sword.Attack();
        if (action != ActionState::AttackA && horizontal.LengthSquared() > 1.0e-6f)
        {
            m_AttackTurnStartYaw = GetTransform().GetRotation().y;
            m_AttackTurnTargetYaw = m_AttackTurnStartYaw + std::remainder(
                std::atan2(-horizontal.x, -horizontal.z) - m_AttackTurnStartYaw, DirectX::XM_2PI);
            m_AttackTurnProgress = 0.0f;
        }
    }
    return true;
}

void LucianCharacter::UpdateActionState(float deltaTime)
{
    (void)deltaTime;
    if (m_LockOnTargetId != 0)
    {
        const auto* target = m_Objects.FindObject(m_LockOnTargetId);
        if (!target || !target->IsActive())
        {
            m_LockOnTargetId = 0;
            m_BufferedAction.reset();
        }
    }
    if (!IsExclusiveAction(m_ActionState)) return;
    if (!GetMovement().IsGrounded() || m_Animation.GetState() != GetActionAnimation(m_ActionState))
    {
        FinishAction();
        return;
    }
    if (TryConsumeBufferedAction()) return;
    if (UpdateAttackSequence()) return;
    switch (m_ActionState)
    {
    case ActionState::RunTurn180:
        if (m_Animation.HasFinished()) FinishAction();
        break;
    case ActionState::DashForward:
    case ActionState::DashBackward:
        if (m_ActionElapsedSeconds >= m_Actions.Find(GetActionAnimation(m_ActionState))->DurationSeconds)
        {
            m_CanContinueDashAsRun = true;
            FinishAction();
        }
        break;
    default:
        break;
    }
}

bool LucianCharacter::UpdateAttackSequence()
{
    if (m_BufferedAction && !m_BufferedAction->RemainingSeconds && IsAttackComboReady())
    {
        const auto buffered = *m_BufferedAction;
        m_BufferedAction.reset();
        if (TryStartAction(buffered.Target, buffered.Direction) == ActionResult::Started) return true;
    }
    switch (m_ActionState)
    {
    case ActionState::AttackA:
        if (m_Animation.HasFinished()) BeginAction(ActionState::AttackARecovery, DirectX::SimpleMath::Vector3::Zero);
        return true;
    case ActionState::AttackARecovery:
        if (GetActionPlaybackSeconds() >= std::min(
            m_Animation.GetDurationSeconds(GetActionAnimation(m_ActionState)), m_Actions.Find(GetActionAnimation(m_ActionState))->MaxSeconds) ||
            (!IsMovementLocked() && GetMoveDirection().LengthSquared() > 1.0e-6f))
            FinishAction();
        return true;
    case ActionState::AttackB:
        if (m_Animation.HasFinished()) BeginAction(ActionState::AttackBRecovery, DirectX::SimpleMath::Vector3::Zero);
        return true;
    case ActionState::AttackBRecovery:
        if (GetActionPlaybackSeconds() >= std::min(
            m_Animation.GetDurationSeconds(GetActionAnimation(m_ActionState)), m_Actions.Find(GetActionAnimation(m_ActionState))->MaxSeconds) ||
            (!IsMovementLocked() && GetMoveDirection().LengthSquared() > 1.0e-6f))
            FinishAction();
        return true;
    case ActionState::AttackC:
        if (GetActionPlaybackSeconds() >= std::min(m_Animation.GetDurationSeconds(AnimationState::AttackC),
            m_Actions.AttackC.MaxSeconds)) FinishAction();
        return true;
    default:
        return false;
    }
}

void LucianCharacter::FinishAction()
{
    m_ActionState = ActionState::Locomotion;
    m_ActionElapsedSeconds = 0.0f;
    m_BufferedAction.reset();
    m_AttackTurnProgress = 1.0f;
}

const LucianActionSettings* LucianCharacter::GetAttackMovementSettings() const
{
    switch (m_ActionState)
    {
    case ActionState::AttackA: return &m_Actions.AttackA;
    case ActionState::AttackB: return &m_Actions.AttackB;
    case ActionState::AttackC: return &m_Actions.AttackC;
    default: return nullptr;
    }
}

bool LucianCharacter::IsAttackComboReady() const
{
    const auto* settings = GetAttackMovementSettings();
    return settings && (settings->ComboGate >= 1.0f ? m_Animation.HasFinished() :
        m_Animation.GetNormalizedTime() >= settings->ComboGate);
}

float LucianCharacter::GetActionPlaybackSeconds() const
{
    return m_Animation.GetNormalizedTime() * m_Animation.GetDurationSeconds(GetActionAnimation(m_ActionState));
}

bool LucianCharacter::IsMovementLocked() const
{
    if (IsRecovery(m_ActionState))
        return GetActionPlaybackSeconds() < std::max(0.0f,
            std::min(m_Animation.GetDurationSeconds(GetActionAnimation(m_ActionState)), m_Actions.Find(GetActionAnimation(m_ActionState))->MaxSeconds) -
            m_Actions.Find(GetActionAnimation(m_ActionState))->MoveCancelTailSeconds);
    return IsExclusiveAction(m_ActionState);
}

// ===== インタラクション・ロックオン・補助入力 =====
LucianCharacter::ActionResult LucianCharacter::TryInteract()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;
    // 未実装。所属シーンから近くの対話・操作対象を探し、その対象へ要求する。
    return ActionResult::NotImplemented;
}

LucianCharacter::ActionResult LucianCharacter::TryToggleLockOn()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;
    // 未実装。対象候補と視界を確認し、選択した物件の Id を保存する。
    return ActionResult::NotImplemented;
}

LucianCharacter::ActionResult LucianCharacter::TryChangeLockOnTarget(bool next)
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;
    (void)next;
    // 未実装。現在の対象から前・次の候補へ切り替える。
    return ActionResult::NotImplemented;
}

void LucianCharacter::UpdateSelfDestructInput(bool held, bool released, float deltaTime)
{
    (void)held;
    (void)released;
    (void)deltaTime;
    // 未実装。長押し成立時に TryStartAction(SelfDestruct) を一度だけ要求する。
}

// ===== アニメーションイベント・装備・当たり判定の同期 =====
void LucianCharacter::UpdateAnimationEvents()
{
    for (const auto& event : m_Animation.GetTriggeredEvents())
    {
        (void)event;
        // 未実装。Footstep・攻撃などのイベントを SoundManager の登録済み音へ対応付ける。
    }
}

void LucianCharacter::UpdateSwordCollider()
{
    CollisionBoundingSphere sphere;
    if (!m_Sword.TryGetAttackCollider(sphere))
    {
        if (auto* attack = FindCollider(m_SwordColliderId)) attack->Enabled = false;
        return;
    }
    auto* attack = FindCollider(m_SwordColliderId);
    if (!attack)
    {
        Collider collider;
        collider.type = ColliderType::Sphere;
        collider.kind = ColliderKind::Attack;
        m_SwordColliderId = AddCollider(std::move(collider)).GetId();
        attack = FindCollider(m_SwordColliderId);
    }
    attack->sphere = sphere;
    attack->Enabled = true;
}

void LucianCharacter::OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
{
    if (!IsAlive() || ownCollider.kind != ColliderKind::Attack || otherCollider.kind != ColliderKind::Hurt)
        return;
    (void)other;
    // 未実装。同じ攻撃での重複命中を防ぎ、対象の体力へダメージを渡す。
}

void LucianCharacter::UpdateWeapons(float deltaTime)
{
    const auto& transform = GetTransform();
    m_Drone.Update(transform.GetPosition(), transform.GetRotation().y, deltaTime);
    // Animator の現在姿勢を渡す。武器側はキャラクターや入力を読み取らない。
    m_Sword.Update(transform.GetWorldMatrix(),
        m_Animation.GetNodeModelMatrix(m_Sword.GetGripNodeIndex()),
        m_Animation.GetNodeModelMatrix(m_Sword.GetBackNodeIndex()),
        IsCombatModeActive(), deltaTime);
}

// ===== 顔 SDF の設定とキャラクター描画 =====
void LucianCharacter::BindFaceSDF()
{
    using namespace DirectX::SimpleMath;
    // V1 と同じ Head の現在姿勢から、モデルの -Z 前方・+X 右・+Y 上を求める。
    const Matrix headWorld = m_Animation.GetNodeModelMatrix(m_HeadNodeIndex) * GetTransform().GetWorldMatrix();
    Vector3 forward = Vector3::TransformNormal({0.0f, 0.0f, -1.0f}, headWorld);
    Vector3 right = Vector3::TransformNormal(Vector3::UnitX, headWorld);
    Vector3 up = Vector3::TransformNormal(Vector3::Up, headWorld);
    forward.Normalize();
    right.Normalize();
    up.Normalize();
    Renderer::GetInstance()->SetFaceSDF(forward, right, up, true);
    m_FaceSDFTexture->SetGpu(ShaderSlots::FaceSDFTexture);
}

void LucianCharacter::Draw()
{
    if (!IsAlive() || !m_Model || !m_Shader) return;
    const auto renderer = Renderer::GetInstance();
    // V1 と同じく、髪や服の両面を描画する。後続物件には既定の Cull を戻す。
    renderer->SetCullMode(D3D11_CULL_NONE);
    m_Shader->SetGpu();
    renderer->BindToonForDraw(m_AreaMaskTexture.get());
    renderer->BindAlphaDither(m_AlphaDitherParams);
    if (m_FaceSDFEnabled)
        BindFaceSDF();
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    m_Model->Draw(GetTransform().GetWorldMatrix(), m_Appearance);
    renderer->SetCullMode(D3D11_CULL_BACK);
    // 次の装備・物件へ、顔のマスクや頭の姿勢を残さない。
    renderer->BindToonForDraw();
    m_Sword.Draw(m_AlphaDitherParams);
    m_Drone.Draw();
}

// ===== ドローン攻撃・ダメージ・死亡処理 =====
void LucianCharacter::FireDrone()
{
    if (IsAlive())
        m_Drone.Fire(m_Objects);
}

void LucianCharacter::OnDamaged()
{
    m_BufferedAction.reset();
}

void LucianCharacter::OnDeath()
{
    SetInputEnabled(false);
    m_ActionState = ActionState::Dead;
    m_BufferedAction.reset();
    m_LockOnTargetId = 0;
    m_Drone.StopFiring();
    if (auto* attack = FindCollider(m_SwordColliderId)) attack->Enabled = false;
    UpdateDeathPresentation(0.0f);
    // 発射済みの弾はシーンの集合が所有し、Lucian とは独立して更新する。
}

void LucianCharacter::UpdateDeathPresentation(float deltaTime)
{
    (void)deltaTime;
    // 未実装。死亡素材・演出を再生し、終了後に集合へ削除を予約する。
}

// ===== 移動量・移動速度・移動アニメーションの更新 =====
void LucianCharacter::UpdateLocomotion(float deltaTime, const StageCollisionData& stageCollision, float attackMoveDistance)
{
    using namespace DirectX::SimpleMath;
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;
    const auto input = InputActions::GetInstance();
    const Vector3 direction = GetMoveDirection();
    const bool moving = direction.LengthSquared() > 1.0e-6f;
    const bool walk = IsInputEnabled() && input->IsDown(InputAction::Walk);
    if (IsExclusiveAction(m_ActionState) || !IsInputEnabled() || walk || !moving)
    {
        m_CanContinueDashAsRun = false;
    }
    else if (m_CanContinueDashAsRun)
    {
        Vector3 normalizedDirection = direction;
        normalizedDirection.Normalize();
        m_CanContinueDashAsRun = m_DashDirection.Dot(normalizedDirection) >= kDashRunDirectionDot;
    }
    const bool run = IsInputEnabled() && !walk &&
        (input->IsDown(InputAction::Dash) || m_CanContinueDashAsRun);
    const bool locked = IsMovementLocked();
    const bool jumpRequested = IsInputEnabled() && input->IsPressed(InputAction::Jump) && !locked;
    // 入力はこのフレームで一度だけ読み、移動後に同じ値で通常状態を更新する。
    const LocomotionInput locomotionInput{direction, moving, walk, run, locked, jumpRequested};
    ApplyMovement(deltaTime, stageCollision, locomotionInput, attackMoveDistance);
    UpdateLocomotionState(deltaTime, locomotionInput);
}

void LucianCharacter::ApplyMovement(float deltaTime, const StageCollisionData& stageCollision,
    const LocomotionInput& locomotionInput, float attackMoveDistance)
{
    using namespace DirectX::SimpleMath;
    auto& movement = GetMovement();
    const auto& groundSpeed = locomotionInput.Walk ? m_Actions.Walk :
        locomotionInput.Run ? m_Actions.Run : m_Actions.Jog;
    // 初速・加減速の適用は未実装。通常移動の目標速度と空中上限だけを反映する。
    const bool useAirSpeed = !movement.IsGrounded() || locomotionInput.JumpRequested;
    const float speed = useAirSpeed ? std::min(groundSpeed.MaxSpeed, m_Actions.AirIdle.MaxSpeed) :
        groundSpeed.MaxSpeed;
    const auto rootMotion = m_Animation.ConsumeRootMotionDelta();
    // 壁に阻まれた分は持ち越さず、今回のアニメーション区間の距離だけを渡す。
    Vector3 displacement = m_AttackMoveDirection * attackMoveDistance;
    if (m_ActionState == ActionState::RunTurn180)
    {
        // クリップ内の移動軸は転向開始時の座標系。現在の Actor Yaw で二重に回さない。
        displacement = Vector3::TransformNormal(rootMotion.Translation,
            Matrix::CreateScale(GetTransform().GetScale()) * Matrix::CreateRotationY(m_ActionStartYaw));
        auto rotation = GetTransform().GetRotation();
        rotation.y += rootMotion.Yaw;
        GetTransform().SetRotation(rotation);
    }
    else if (IsDash(m_ActionState))
    {
        const auto& dash = *m_Actions.Find(GetActionAnimation(m_ActionState));
        displacement = m_DashDirection * (DashDistanceAt(m_ActionElapsedSeconds + deltaTime, dash) -
            DashDistanceAt(m_ActionElapsedSeconds, dash));
        m_ActionElapsedSeconds += deltaTime;
    }
    else if (!locomotionInput.MovementLocked && locomotionInput.Moving)
    {
        displacement = locomotionInput.Direction * speed * deltaTime;
        Vector3 rotation = GetTransform().GetRotation();
        const float targetYaw = std::atan2(-locomotionInput.Direction.x, -locomotionInput.Direction.z);
        const float yawDifference = std::remainder(targetYaw - rotation.y, DirectX::XM_2PI);
        const float maxTurn = DirectX::XMConvertToRadians(groundSpeed.TurnDegreesPerSecond) * deltaTime;
        rotation.y += std::clamp(yawDifference, -maxTurn, maxTurn);
        GetTransform().SetRotation(rotation);
    }
    if ((m_ActionState == ActionState::AttackB || m_ActionState == ActionState::AttackC) &&
        m_AttackTurnProgress < 1.0f)
    {
        const float turnSeconds = GetAttackMovementSettings()->TurnSeconds;
        m_AttackTurnProgress = turnSeconds > 0.0f ?
            std::min(m_AttackTurnProgress + deltaTime / turnSeconds, 1.0f) : 1.0f;
        auto rotation = GetTransform().GetRotation();
        rotation.y = m_AttackTurnStartYaw + (m_AttackTurnTargetYaw - m_AttackTurnStartYaw) * m_AttackTurnProgress;
        GetTransform().SetRotation(rotation);
    }
    movement.Update(GetTransform(), stageCollision, displacement,
        locomotionInput.JumpRequested, deltaTime);
    if (movement.DidJumpThisFrame())
        m_BufferedAction.reset();
    else if (m_BufferedAction && m_BufferedAction->Target == ActionState::JumpStart &&
        movement.IsGrounded() && !locomotionInput.MovementLocked)
    {
        // 着地したフレームで初速だけ適用する。deltaTime を二度進めない。
        movement.Update(GetTransform(), stageCollision, Vector3::Zero, true, 0.0f);
        if (movement.DidJumpThisFrame()) m_BufferedAction.reset();
    }
    if (auto* body = FindCollider(m_BodyColliderId)) body->capsule = movement.GetCapsule();
}

void LucianCharacter::UpdateLocomotionState(float deltaTime, const LocomotionInput& locomotionInput)
{
    auto& movement = GetMovement();
    using State = LucianAnimationController::State;
    if (IsExclusiveAction(m_ActionState))
    {
        m_CombatIdleSeconds = 0.0f;
        if (movement.IsGrounded()) return;
        FinishAction();
    }
    const State current = m_Animation.GetState();
    const State idle = IsCombatModeActive() ? State::CombatIdle : State::Idle;
    State next = !locomotionInput.Moving ? idle : locomotionInput.Walk ? State::Walk :
        locomotionInput.Run ? State::Run : State::Jog;
    if (movement.DidJumpThisFrame()) next = State::JumpStart;
    else if (!movement.IsGrounded())
        next = current == State::JumpStart && !m_Animation.HasFinished() ? State::JumpStart : State::AirIdle;
    else if (movement.DidLandThisFrame()) next = State::Land;
    else if (!locomotionInput.Moving && current == State::Land && !m_Animation.HasFinished()) next = State::Land;
    // 戦闘待機を連続して再生した時間だけを数え、走行・空中・着地中は収刀しない。
    if (next == State::CombatIdle)
    {
        m_CombatIdleSeconds = current == State::CombatIdle ? m_CombatIdleSeconds + deltaTime : 0.0f;
        if (m_CombatIdleSeconds >= m_Actions.CombatIdle.TimeoutSeconds)
        {
            SetMode(Mode::Normal);
            next = State::Idle;
        }
    }
    else
        m_CombatIdleSeconds = 0.0f;
    m_Animation.TransitionTo(next);
    if (next == State::Run && locomotionInput.Moving && movement.IsGrounded())
    {
        m_PreviousRunDirection = locomotionInput.Direction;
        m_PreviousRunDirection.Normalize();
        m_RunDirectionMemorySeconds = m_Actions.Run.DirectionMemorySeconds;
    }
    else if (!movement.IsGrounded()) m_RunDirectionMemorySeconds = 0.0f;
    // 待機と移動・ジャンプを記録する。CombatIdle は移動を妨げない。
    m_ActionState = next == State::JumpStart ? ActionState::JumpStart : next == State::AirIdle ?
        ActionState::Airborne : next == State::Land ? ActionState::Landing : next == State::CombatIdle ?
        ActionState::CombatIdle : ActionState::Locomotion;
}

// ===== シャドウマップ用のキャラクター描画 =====
void LucianCharacter::DrawShadow()
{
    if (!IsAlive() || !m_Model || !m_Shader) return;
    // V1 と同じく髪・服は両面を投影し、更新済みの骨姿勢をそのまま使う。
    Renderer::GetInstance()->SetCullMode(D3D11_CULL_NONE);
    m_Shader->SetVertexGpu();
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    m_Model->DrawGeometry(GetTransform().GetWorldMatrix());
    m_Sword.DrawShadow();
    m_Drone.DrawShadow();
}
