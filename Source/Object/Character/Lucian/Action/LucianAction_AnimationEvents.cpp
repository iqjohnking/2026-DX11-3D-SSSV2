#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Audio/SoundManager.h"

#include "Object/Character/Lucian/LucianCharacter.h"

LucianActionController::~LucianActionController()
{
    StopEventSounds(true);
}

// 動作開始時に確定した長さで、現在の段階を起点とする秒数へ変換する。
std::optional<float> LucianActionController::GetEventPhaseSeconds(const LucianActionEventDefinition& event) const
{
    if (event.TimeBasis == LucianEventTime::ClipRatio || (event.Phase && *event.Phase != m_Phase)) return std::nullopt;
    if (event.TimeBasis == LucianEventTime::PhaseSeconds)
    {
        return event.Time;
    }
    float total = 0.0f;
    float start = 0.0f;
    float duration = 0.0f;
    bool isFound = false;
    for (const auto& [phase, seconds] : m_EventPhaseDurations)
    {
        if (phase == m_Phase)
        {
            duration = seconds;
            isFound = true;
        }
        else if (!isFound)
        {
            start += seconds;
        }
        total += seconds;
    }
    if (!isFound) return std::nullopt;
    if (event.TimeBasis == LucianEventTime::PhaseRatio)
    {
        return event.Time * duration;
    }
    const float seconds = event.Time * total - start;
    if (seconds < 0.0f || seconds > duration + 1.0e-6f) return std::nullopt;
    return std::min(seconds, duration);
}

// 全種類のイベントはここだけで効果を実行する。表示用 Animator はこの入口を呼ばない。
void LucianActionController::EmitActionEvent(const LucianActionEventDefinition& event)
{
    const std::string& name = event.Name;
    m_TriggeredEvents.push_back({m_State, m_Phase, name});
    if (name == "HitboxOff")
    {
        m_Character.m_Sword.EndAttackHitboxWindow();
    }
    else if (name == "HitboxOn")
    {
        if (const LucianActionSettings* settings = GetCurrentAttackSettings(); settings && m_Phase != LucianPhase::Landing &&
            (m_Character.GetMovement().IsGrounded() || IsAirAction(m_State)))
        {
            m_Character.m_Sword.EnableAttackHitbox(settings->AttackHitboxRadius);
        }
    }
    else if (name.starts_with("Effect:"))
    {
        m_StartedEffects.push_back({name.substr(7), event.Offset, m_EventActionSerial, event.Phase ? m_PhaseSerial : 0});
    }
    else if (name.starts_with("Sound:"))
    {
        const std::string sound = name.substr(6);
        const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance();
        if (!sounds || !sounds->Play(sound))
        {
            OutputDebugStringA(("Sound playback failed: " + sound + "\n").c_str());
        }
        else if (sounds->IsLooping(sound))
        {
            m_EventSounds.push_back({sound, event.Phase.has_value()});
        }
    }
}

void LucianActionController::StopEventSounds(bool isWholeAction)
{
    const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance();
    for (const EventSound& sound : m_EventSounds)
        if (sounds && (isWholeAction || sound.IsPhaseOwned))
        {
            sounds->Stop(sound.Name);
        }
    std::erase_if(m_EventSounds, [isWholeAction](const EventSound& sound) { return isWholeAction || sound.IsPhaseOwned; });
}

void LucianActionController::EndActionEvents()
{
    StopEventSounds(true);
    ++m_EventActionSerial;
    m_IsEventActionActive = false;
    m_EventDefinitions.clear();
    m_EventFired.clear();
    m_EventPhaseDurations.clear();
}

void LucianActionController::BeginActionEvents(bool isFirstPhase)
{
    ++m_PhaseSerial;
    if (isFirstPhase)
    {
        EndActionEvents();
    }
    else
    {
        StopEventSounds(false);
    }
    if (!m_Character.IsAlive() || m_Character.m_Animation.IsPreviewing()) return;
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (!settings) return;
    if (isFirstPhase)
    {
        m_IsEventActionActive = true;
        m_EventDefinitions = settings->Events;
        m_EventFired.assign(m_EventDefinitions.size(), false);
        for (const LucianActionPhaseSettings& phase : settings->Phases)
            m_EventPhaseDurations.emplace_back(phase.Name, GetPhaseDurationSeconds(phase));
    }
    const float clipPosition = m_Character.m_Animation.GetNormalizedTime();
    for (std::size_t index = 0; index < m_EventDefinitions.size(); ++index)
    {
        const LucianActionEventDefinition& event = m_EventDefinitions[index];
        if (m_EventFired[index] || (event.Phase && *event.Phase != m_Phase))
        {
            continue;
        }
        // 同じ素材の段階変更でも現在位置を使う。通過済みの位置は補完しない。
        const bool isAtEntry = (event.TimeBasis == LucianEventTime::ClipRatio) ?
            std::abs(event.Time - clipPosition) <= 1.0e-6f :
            event.Time == 0.0f && (event.Phase.has_value() || isFirstPhase);
        if (!isAtEntry)
        {
            continue;
        }
        m_EventFired[index] = true;
        EmitActionEvent(event);
    }
}

// 中断でも着地でも、終了イベントを待たずに攻撃判定を閉じる。
void LucianActionController::ExitCurrentAction()
{
    m_Character.m_Sword.DisableAttackHitbox();
    if (Collider* attack = m_Character.FindCollider(m_Character.m_SwordColliderId))
    {
        attack->IsEnabled = false;
    }
}

void LucianActionController::DispatchActionEvents(float previousPhaseSeconds)
{
    if (!m_Character.IsAlive() || m_Character.m_Animation.IsPreviewing()) return;
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return;
    float current = GetActionElapsedSeconds();
    const float stepSeconds = current - previousPhaseSeconds;
    if (stepSeconds <= 0.0f) return;
    if (phase->End == LucianPhaseEnd::Animation || phase->End == LucianPhaseEnd::Time)
    {
        for (const auto& [name, seconds] : m_EventPhaseDurations)
            if (name == m_Phase && current + 1.0e-6f >= seconds)
            {
                current = seconds;
            }
    }
    const Animator::PlaybackStep& clip = m_Character.m_Animation.GetPlaybackStep();
    const double clipAdvance = std::min(clip.AdvanceClipRatio,
        clip.RequestedClipAdvance * std::max(static_cast<double>(current - previousPhaseSeconds) / stepSeconds, 0.0));
    const bool isLooping = m_Character.m_Animation.IsLooping(m_Character.m_Animation.GetState());
    std::vector<std::pair<double, std::size_t>> due;
    for (std::size_t index = 0; index < m_EventDefinitions.size(); ++index)
    {
        const LucianActionEventDefinition& event = m_EventDefinitions[index];
        if ((event.Phase && *event.Phase != m_Phase) || (m_EventFired[index] && event.Repeat == LucianEventRepeat::Once))
        {
            continue;
        }
        if (event.TimeBasis != LucianEventTime::ClipRatio)
        {
            const std::optional<float> seconds = GetEventPhaseSeconds(event);
            if (seconds && *seconds > previousPhaseSeconds && *seconds <= current)
            {
                due.emplace_back((*seconds - previousPhaseSeconds) / stepSeconds, index);
            }
            continue;
        }
        if (clip.AdvanceClipRatio <= 0.0 || clip.RequestedClipAdvance <= 0.0)
        {
            continue;
        }
        double offset = static_cast<double>(event.Time) - clip.StartClipRatio;
        if (offset <= 1.0e-7)
        {
            if (!isLooping)
            {
                continue;
            }
            offset += 1.0;
        }
        while (offset <= clipAdvance + 1.0e-7)
        {
            due.emplace_back(offset / clip.RequestedClipAdvance, index);
            if (!isLooping || event.Repeat == LucianEventRepeat::Once)
            {
                break;
            }
            offset += 1.0;
        }
    }
    // 異なる時計のイベントもフレーム内の通過順に揃える。同時刻は JSON 順を保つ。
    std::stable_sort(due.begin(), due.end(), [](const std::pair<double, std::size_t>& a, const std::pair<double, std::size_t>& b) { return a.first < b.first; });
    for (const auto& [fraction, index] : due)
    {
        (void)fraction;
        m_EventFired[index] = true;
        EmitActionEvent(m_EventDefinitions[index]);
    }
}
