/// @file
/// @brief 現在の入力と動作の接続条件から、表示できる操作の候補を作る。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <optional>

#include "Input/InputActions.h"

#include "Object/Character/Lucian/LucianCharacter.h"

namespace
{
    using ActionState = LucianActionController::ActionState;

    // 規則の移り先を、画面に出す操作提示へ対応させる。提示しないActionは nullopt。
    // 地上の跳躍は、空中では着地までの先行入力になるだけなので提示しない。
    std::optional<ActionHintId> GetHintId(ActionState targetAction, bool isGrounded)
    {
        switch (targetAction)
        {
        case ActionState::AttackA: return ActionHintId::AttackA;
        case ActionState::AttackB: return ActionHintId::AttackB;
        case ActionState::AttackC: return ActionHintId::AttackC;
        case ActionState::AirAttack:
        case ActionState::AirAttackB:
        case ActionState::AirAttackC: return ActionHintId::AirAttack;
        case ActionState::JustEvadeAttack:
        case ActionState::AirJustEvadeAttack: return ActionHintId::JustEvadeCounter;
        case ActionState::JustEvadeWarp: return ActionHintId::JustEvadeWarp;
        case ActionState::HeavyAttack:
        case ActionState::LaunchAttack:
        case ActionState::SlamAttack: return ActionHintId::HeavyAttack;
        case ActionState::AirHeavyAttack: return ActionHintId::AirHeavyAttack;
        case ActionState::JumpStart:
            if (isGrounded)
            {
                return ActionHintId::Jump;
            }
            return std::nullopt;
        case ActionState::DoubleJump: return ActionHintId::DoubleJump;
        case ActionState::DashForward:
        case ActionState::DashBackward:
        case ActionState::AirDashForward:
        case ActionState::AirDashBackward: return ActionHintId::Dodge;
        default: return std::nullopt;
        }
    }
}

// 押すと何が起きるかを、実際の入力処理と同じ規則・同じ順で調べて提示する。入力・時間・回数は消費しない。
// 入力ごとに、今すぐ始められるか先行入力として受け付けられる最初の規則だけを使う。
void LucianActionController::GetActionHints(const Input& input, std::vector<ActionHint>& outHints) const
{
    outHints.clear();
    if (!CanHandleActionInput(input.Direction)) return;

    const bool isGrounded = m_Character.GetMovement().IsGrounded();
    constexpr std::pair<LucianTransitionInput, InputAction> kHintInputs[] =
    {
        {LucianTransitionInput::LightAttackPressed, InputAction::LightAttack},
        {LucianTransitionInput::HeavyAttackPressed, InputAction::HeavyAttack},
        {LucianTransitionInput::JumpPressed, InputAction::Jump},
        {LucianTransitionInput::DashPressed, InputAction::Dash},
    };
    for (const auto& [transitionInput, button] : kHintInputs)
    {
        for (const LucianTransitionRule& rule : GetCurrentTransitionRules())
        {
            if (rule.Input != transitionInput || !IsTransitionConditionMet(rule, input.Direction))
            {
                continue;
            }
            const std::optional<float> secondsUntilOpen = GetSecondsUntilTransitionOpens(rule);
            if (!secondsUntilOpen.has_value())
            {
                continue;
            }
            const bool canStart = secondsUntilOpen.value() <= 1.0e-6f && CanStartAction(rule.Target, input.Direction);
            const bool canBuffer = rule.BufferSeconds > 0.0f && secondsUntilOpen.value() <= rule.BufferSeconds + 1.0e-6f;
            if (!canStart && !canBuffer)
            {
                continue;
            }
            if (const std::optional<ActionHintId> hint = GetHintId(rule.Target, isGrounded))
            {
                if (*hint != ActionHintId::JustEvadeCounter || canStart)
                {
                    outHints.push_back({*hint, button});
                }
            }
            break;
        }
    }

    // 別のActionが予約済みなら、自然終了からの Run 接続は案内しない。
    if (!m_BufferedAction && CanContinueDashAsRun(input.Direction))
    {
        outHints.push_back({ActionHintId::ContinueRun, InputAction::Move, true});
    }
}
