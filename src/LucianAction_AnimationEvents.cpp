#include "LucianActionController.h"

#include "LucianCharacter.h"

#include <algorithm>
#include <utility>

// 全体進度・段階進度・段階内の秒数を、現在の段階を起点とする実時間へ揃える。
// Animation 終了の段階も長さだけを参照し、イベント判定には再生位置を使わない。
std::optional<float> LucianActionController::GetEventPhaseSeconds(const LucianActionEventDefinition& event) const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    const LucianActionSettings* action = GetCurrentSettings();
    if (!phase || !action) return std::nullopt;
    const float duration = GetPhaseDurationSeconds(*phase);
    if (event.Phase)
    {
        if (*event.Phase != m_Phase) return std::nullopt;
        // 秒数指定は不定長の段階に限るため、段階の長さに関係なく経過時間で比べる。
        if (event.Seconds) return *event.Seconds;
        return event.Progress * duration;
    }
    const std::optional<float> total = GetTotalActionSeconds();
    if (!total) return std::nullopt;
    float start = 0.0f;
    for (const LucianActionPhaseSettings& entry : action->Phases)
    {
        if (entry.Name == m_Phase) break;
        start += GetPhaseDurationSeconds(entry);
    }
    const float seconds = event.Progress * *total - start;
    if (seconds < 0.0f || seconds > duration + 1.0e-6f) return std::nullopt;
    // 境界上の全体イベントは前段階の末尾で一度だけ発行する。
    if (start > 0.0f && seconds == 0.0f) return std::nullopt;
    return std::min(seconds, duration);
}

void LucianActionController::EmitActionEvent(const std::string& name)
{
    m_TriggeredEvents.push_back({m_State, m_Phase, name});
    ApplyActionEvent(name);
}

// 通知と効果は別。新しい名前の効果はここ、または GetTriggeredEvents の受け手で実装する。
void LucianActionController::ApplyActionEvent(const std::string& name)
{
    if (name == "HitboxOff")
        m_Character.m_Sword.EndAttackHitboxWindow();
    else if (name == "HitboxOn")
    {
        const LucianActionSettings* settings = GetCurrentAttackSettings();
        if (settings && m_Phase != LucianPhase::Landing &&
            (m_Character.GetMovement().IsGrounded() || m_State == State::AirHeavyAttack))
            m_Character.m_Sword.EnableAttackHitbox(settings->AttackHitboxCenter, settings->AttackHitboxRadius);
    }
}

// 段階の開始ごとに呼ぶ。正式開始時だけ 0 のイベントと効果を発行する。表示の先行ブレンドやプレビューでは発行しない。
void LucianActionController::BeginActionEvents(bool firstPhase)
{
    ++m_PhaseSerial;
    if (!m_Character.IsAlive() || m_Character.m_Animation.IsPreviewing()) return;
    const LucianActionSettings* settings = GetCurrentSettings();
    if (!settings) return;
    for (const LucianActionEventDefinition& event : settings->Events)
    {
        if (event.Seconds || event.Progress != 0.0f) continue;
        if (event.Phase ? *event.Phase == m_Phase : firstPhase) EmitActionEvent(event.Name);
    }
    if (const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings())
    {
        for (const LucianPhaseEffectSettings& effect : phase->Effects)
            if (!effect.Seconds && effect.Progress == 0.0f) m_StartedEffects.push_back({effect, m_PhaseSerial});
    }
    // 段階は常に再生範囲の先頭（0 秒）から始まるため、途中開始で飛ばすイベントはない。
}

// 攻撃判定を必ず閉じる。中断でも着地でも、終了イベントを待たずに後片付けする。
// 動作・段階・先行入力は変えない。動作全体の終了は FinishAction が行う。
void LucianActionController::ExitCurrentAction()
{
    m_Character.m_Sword.DisableAttackHitbox();
    if (Collider* attack = m_Character.FindCollider(m_Character.m_SwordColliderId))
        attack->Enabled = false;
}

void LucianActionController::DispatchActionEvents(float previousPhaseSeconds)
{
    if (!m_Character.IsAlive() || m_Character.m_Animation.IsPreviewing()) return;
    const LucianActionSettings* settings = GetCurrentSettings();
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!settings || !phase) return;
    float previous = previousPhaseSeconds;
    float current = GetActionElapsedSeconds();
    if (phase->End == LucianPhaseEnd::Animation || phase->End == LucianPhaseEnd::Time)
    {
        const float duration = GetPhaseDurationSeconds(*phase);
        // 終了判定と同じ許容差で末尾を扱い、1 のイベントを取りこぼさない。
        if (current + 1.0e-6f >= duration) current = duration;
        if (previous + 1.0e-6f >= duration) previous = duration;
    }
    std::vector<std::pair<float, const LucianActionEventDefinition*>> due;
    for (const LucianActionEventDefinition& event : settings->Events)
    {
        const std::optional<float> seconds = GetEventPhaseSeconds(event);
        if (seconds && *seconds > previous && *seconds <= current) due.emplace_back(*seconds, &event);
    }
    // 一フレームで複数のイベントを通過しても、JSON の並びではなく時刻順で処理する。
    std::stable_sort(due.begin(), due.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [seconds, event] : due)
    {
        (void)seconds;
        if (event) EmitActionEvent(event->Name);
    }
    // 段階の効果も同じ動作時計で開始する。秒数指定は不定長の段階だけなので、段階の長さに関係なく比べる。
    const float duration = GetPhaseDurationSeconds(*phase);
    for (const LucianPhaseEffectSettings& effect : phase->Effects)
    {
        if (!effect.Seconds && effect.Progress == 0.0f) continue;
        const float start = (effect.Seconds) ? *effect.Seconds : effect.Progress * duration;
        if (start > previous && start <= current) m_StartedEffects.push_back({effect, m_PhaseSerial});
    }
}
