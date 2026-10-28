#include "LucianActionController.h"

#include "InputActions.h"
#include "LucianCharacter.h"

void LucianActionController::GetActionHints(const Input& input, std::vector<ActionHint>& outHints) const
{
    std::vector<ActionHint>& hints = outHints;
    hints.clear();
    if (!CanHandleActionInput(input.Direction)) return;

    // 実際の攻撃要求と同じ入口で、連段先・受付時刻・入力枠を確認する。
    // 再入力で方向と期限を更新できるため、保存中の動作も案内する。
    const std::optional<State> attack = GetAttackInputTarget(input.Direction);
    if (attack && CanBeginAction(*attack))
    {
        switch (*attack)
        {
        case State::AttackA: hints.push_back({ActionHintId::AttackA, InputAction::LightAttack}); break;
        case State::AttackB: hints.push_back({ActionHintId::AttackB, InputAction::LightAttack}); break;
        case State::AttackC: hints.push_back({ActionHintId::AttackC, InputAction::LightAttack}); break;
        default: break;
        }
    }

    if (CanStartAction(State::HeavyAttack, input.Direction))
    {
        hints.push_back({ActionHintId::HeavyAttack, InputAction::HeavyAttack});
    }
    else if (CanStartAction(State::AirHeavyAttack, input.Direction))
    {
        hints.push_back({ActionHintId::AirHeavyAttack, InputAction::HeavyAttack});
    }

    if (CanOfferInput(State::JumpStart, input.Direction) && m_Character.GetMovement().IsGrounded())
    {
        hints.push_back({ActionHintId::Jump, InputAction::Jump});
    }
    else if (CanStartAction(State::DoubleJump, input.Direction))
    {
        hints.push_back({ActionHintId::DoubleJump, InputAction::Jump});
    }

    const State dodge = (input.Direction.LengthSquared() > 1.0e-6f) ? State::DashForward : State::DashBackward;
    if (CanOfferInput(dodge, input.Direction))
    {
        hints.push_back({ActionHintId::Dodge, InputAction::Dash});
    }

    // 別の動作が予約済みなら、自然終了からの Run 接続は案内しない。
    if (!m_BufferedAction && CanContinueDashAsRun(input))
    {
        hints.push_back({ActionHintId::ContinueRun, InputAction::Move, true});
    }
}
