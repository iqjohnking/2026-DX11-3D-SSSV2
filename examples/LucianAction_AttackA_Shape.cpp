// 構造確認用の草案。ゲーム・プロジェクト・ビルドには接続しない。
// 既存の LucianActionController に追加するメソッドの「形」だけを示す。
// 新しいメソッドの宣言と共通処理の接続は省略しているため、そのままの実装ではない。
//
// 読む順序:
//   1. 開始条件
//   2. 開始時の効果
//   3. 入力: 閃避 → 収刀中のジャンプ → B 入力
//   4. 攻撃本体: 閃避 → B 接続 → 自然終了
//   5. 前進距離
//   6. 収刀: 閃避 → 移動取消 → 自然終了
//   7. 終了時の清理
//
// 入力のボタン名・割当は既存 InputActions のまま使う。
// 攻撃 A と収刀は同じファイルで読むが、今回は時間軸や実際の規則を再設計しない。

#include "../src/LucianActionController.h"
#include "../src/LucianCharacter.h"

#include <algorithm>
#include <cmath>

using State = LucianActionController::State;
using Animation = LucianAnimationState;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// ===== 1. A を開始できる条件 =====
bool LucianActionController::CanStartAttackA() const
{
    if (!m_Character.IsAlive() || !m_Character.IsInputEnabled())
        return false;
    if (!m_Character.GetMovement().IsGrounded())
        return false;
    if (!m_Character.m_Animation.HasState(Animation::AttackA))
        return false;

    return m_State == State::Locomotion ||
           m_State == State::CombatIdle ||
           m_State == State::Landing;
}

// ===== 2. アニメーション待ちが終わり、実際に A に入る時 =====
void LucianActionController::EnterAttackA()
{
    // A は入力方向へ振り向かず、開始時の Actor の正面を固定する。
    m_ActionStartYaw = m_Character.GetTransform().GetRotation().y;
    m_AttackMoveDirection = Vector3::TransformNormal(
        Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));

    m_IsRunning = false;
    m_RunDirectionMemorySeconds = 0.0f;
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    m_Character.m_Sword.Attack();
}

// ===== 3. A 本体・収刀中の入力 =====
void LucianActionController::HandleAttackAInput(const Input& input)
{
    if (!m_Character.IsAlive() || !m_Character.IsInputEnabled())
        return;
    if (!m_Character.GetMovement().IsGrounded())
        return;

    // 閃避は先行入力として保存する。実行できる時刻は本体と収刀で異なる。
    if (input.DashPressed)
    {
        const bool hasDirection = input.Direction.x * input.Direction.x +
                                  input.Direction.z * input.Direction.z > 1.0e-6f;
        const State target = hasDirection ? State::DashForward : State::DashBackward;
        const float lifetime = hasDirection ? m_Character.m_Actions.DashForward.InputBufferSeconds :
                                             m_Character.m_Actions.DashBackward.InputBufferSeconds;
        StoreActionInput(target, input.Direction, lifetime, BufferPriority::Dodge);
    }

    // 接地ジャンプは収刀の先頭から許可する。移動取消の末尾制限とは別。
    const bool dodgeWaiting = m_PendingAction &&
        (m_PendingAction->Target == State::DashForward || m_PendingAction->Target == State::DashBackward);
    if (m_State == State::AttackARecovery && input.JumpPressed && !dodgeWaiting)
    {
        if (input.AttackPressed)
            m_Character.SetMode(LucianCharacter::Mode::Combat);
        FinishAction();
        RequestGroundJumpForMovement();
        return;
    }

    if (!input.AttackPressed)
        return;
    m_Character.SetMode(LucianCharacter::Mode::Combat);

    // 既に連段入力がある場合は、後押しで方向や受付時刻を更新しない。
    if (m_BufferedAction && !m_BufferedAction->RemainingSeconds)
        return;

    // 収刀中は B に直接接続できる。
    if (m_State == State::AttackARecovery)
    {
        RequestAllowedAction(State::AttackB, input.Direction, true);
        return;
    }

    const LucianActionSettings& settings = m_Character.m_Actions.AttackA;
    const LucianAnimationController& animation = m_Character.m_Animation;
    const float progress = animation.GetNormalizedTime();
    const bool comboReady = settings.ComboGate >= 1.0f ? animation.HasFinished() :
                                                       progress >= settings.ComboGate;

    if (comboReady)
    {
        RequestAllowedAction(State::AttackB, input.Direction, true);
        return;
    }

    // 接続位置の手前だけで B を保存する。秒数で失効する入力ではない。
    const float secondsUntilCombo = (settings.ComboGate - progress) *
        animation.GetDurationSeconds(Animation::AttackA);
    if (secondsUntilCombo > 0.0f && secondsUntilCombo <= settings.ComboInputLeadSeconds)
        StoreActionInput(State::AttackB, input.Direction, std::nullopt, BufferPriority::Attack);
}

// ===== 4. A 本体の接続・取消・自然終了 =====
void LucianActionController::UpdateAttackA()
{
    const LucianAnimationController& animation = m_Character.m_Animation;
    if (!m_Character.GetMovement().IsGrounded() || animation.GetState() != Animation::AttackA)
    {
        FinishAction();
        return;
    }
    if (m_PendingAction)
        return;

    const bool finished = animation.HasFinished();

    // 本体中の先行閃避は、A のアニメーション終了まで待つ。
    if (finished && m_BufferedAction && m_BufferedAction->RemainingSeconds)
    {
        const BufferedAction request = *m_BufferedAction;
        const bool dodge = request.Target == State::DashForward || request.Target == State::DashBackward;
        if (dodge && RequestAllowedAction(request.Target, request.Direction, true))
            return;
    }

    const LucianActionSettings& settings = m_Character.m_Actions.AttackA;
    const bool comboReady = settings.ComboGate >= 1.0f ? finished :
        animation.GetNormalizedTime() >= settings.ComboGate;
    if (comboReady && m_BufferedAction && m_BufferedAction->Target == State::AttackB)
    {
        const Vector3 direction = m_BufferedAction->Direction;
        m_BufferedAction.reset();
        if (RequestAllowedAction(State::AttackB, direction, true))
            return;
    }

    // 入力がなくても収刀に進む。この自然終了だけは入力有効性を要求しない。
    if (finished)
        RequestAllowedAction(State::AttackARecovery, Vector3::Zero, false);
}

// ===== 5. A の前進: 既存の衝突解算へ渡す一フレーム分の距離 =====
Vector3 LucianActionController::CalculateAttackAMovement(float previousProgress, float currentProgress) const
{
    const LucianActionSettings& settings = m_Character.m_Actions.AttackA;
    const float window = settings.MoveEndNormalizedTime - settings.MoveStartNormalizedTime;
    const float before = std::clamp((previousProgress - settings.MoveStartNormalizedTime) / window, 0.0f, 1.0f);
    const float after = std::clamp((currentProgress - settings.MoveStartNormalizedTime) / window, 0.0f, 1.0f);

    // 壁で失った距離は取り戻さない。前後の再生位置の差だけを物理へ渡す。
    return m_AttackMoveDirection * settings.ForwardDistance * (after - before);
}

// ===== 6. A の収刀: 移動・閃避は末尾だけ、B とジャンプは上の入力処理 =====
void LucianActionController::UpdateAttackARecovery(const Input& input)
{
    const LucianAnimationController& animation = m_Character.m_Animation;
    if (!m_Character.GetMovement().IsGrounded() || animation.GetState() != Animation::AttackARecovery)
    {
        FinishAction();
        return;
    }
    if (m_PendingAction)
        return;

    const LucianActionSettings& settings = m_Character.m_Actions.AttackARecovery;
    const float duration = std::min(settings.DurationSeconds,
        animation.GetDurationSeconds(Animation::AttackARecovery));
    const float elapsed = animation.GetNormalizedTime() *
        animation.GetDurationSeconds(Animation::AttackARecovery);
    const float unlockTime = std::max(0.0f, duration - settings.MoveCancelTailSeconds);
    const bool movementUnlocked = elapsed >= unlockTime;

    if (movementUnlocked && m_BufferedAction && m_BufferedAction->RemainingSeconds)
    {
        const BufferedAction request = *m_BufferedAction;
        const bool dodge = request.Target == State::DashForward || request.Target == State::DashBackward;
        if (dodge && RequestAllowedAction(request.Target, request.Direction, true))
            return;
    }

    const bool moving = input.Direction.LengthSquared() > 1.0e-6f;
    if (movementUnlocked && moving)
    {
        FinishAction();
        return;
    }
    if (elapsed >= duration)
        FinishAction();
}

// ===== 7. A 本体・収刀から実際に離れる時 =====
void LucianActionController::ExitAttackA()
{
    // 入力の破棄・Pending の終了は共通の切替処理が担当する。
    // 待機要求を受けた時点では呼ばず、正式な動作が切り替わる時に呼ぶ。
    m_AttackMoveDirection = Vector3::Zero;
    m_AttackTurnProgress = 1.0f;
}

// ===== ここから下は共通処理の接続案。A の特殊ルールは置かない =====
bool LucianActionController::RequestAllowedAction(State target, const Vector3& direction, bool requiresInput)
{
    // 上で許可条件を判定済み。ここは開始するか、素材の出口を待つかだけを扱う。
    if (BeginAction(target, direction, requiresInput))
        return true;
    return m_PendingAction && m_PendingAction->Target == target;
}

void LucianActionController::StoreActionInput(State target, const Vector3& direction,
    std::optional<float> lifetime, BufferPriority priority)
{
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z))
        return;
    if (lifetime && *lifetime <= 0.0f)
        return;
    if (!m_Character.m_Animation.HasState(GetActionAnimation(target)))
        return;
    if (m_BufferedAction && m_BufferedAction->Priority >= priority)
        return;
    m_BufferedAction = BufferedAction{target, direction, lifetime, priority};
}

// 共通排程に接続する時の契約:
//   - HandleAttackAInput は現在と同じ入力処理の位置で呼ぶ。
//   - UpdateAttackA / UpdateAttackARecovery は現在の UpdateCompletion の位置で呼ぶ。
//   - CalculateAttackAMovement は前後のアニメーションを一度だけサンプルして呼ぶ。
//   - RequestGroundJumpForMovement は後段の物理に JumpRequested を渡すだけ。
//   - BeginAction は受付時に Enter/Exit しない。Pending が実行される時に切り替える。
//   - 先行入力の時間更新・入力無効化・被弾・死亡時の清理は既存の共通排程で行う。
//
// 調整する場所:
//   src/LucianActionSettings.h の AttackA / AttackARecovery をそのまま参照する。
//   草案作成時点: 前進 1.2、移動区間 0.1～0.3、B の先行入力 0.12 秒、
//                 収刀上限 0.5 秒、移動取消は最後の 0.1 秒。
