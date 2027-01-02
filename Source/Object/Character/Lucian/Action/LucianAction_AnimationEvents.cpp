/// @file
/// @brief 動作の再生位置を監視し、イベントの音、エフェクト、攻撃判定などを適用する。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

#include "Audio/SoundManager.h"
#include "Camera/CameraManager.h"

#include "Object/Character/Lucian/LucianCharacter.h"

LucianActionController::~LucianActionController()
{
    StopEventSounds(true);
}

// ===== 開始 =====

void LucianActionController::BeginActionEvents(bool isActionStart, bool isKeepingRunCameraShot)
{
    ++m_PhaseSerial;
    if (isActionStart)
    {
        EndActionEvents(isKeepingRunCameraShot);
    }
    else
    {
        StopEventSounds(false);
    }
    if (!m_Character.IsAlive() || m_Character.m_AnimationController.IsPreviewing()) return;

    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (!settings) return;

    if (isActionStart)
    {
        m_IsActionEventActive = true;
        m_EventDefinitions = settings->Events;
        m_EventFired.assign(m_EventDefinitions.size(), false);
        for (const LucianActionPhaseSettings& phase : settings->Phases)
        {
            m_EventPhaseDurations.emplace_back(phase.Phase, GetPhaseDurationSeconds(phase));
        }
    }
    const float clipRatio = m_Character.m_AnimationController.GetClipRatio();
    for (std::size_t index = 0; index < m_EventDefinitions.size(); ++index)
    {
        const LucianActionEventDefinition& event = m_EventDefinitions[index];
        if (m_EventFired[index] || (event.Phase && *event.Phase != m_ActionPhase))
        {
            continue;
        }
        // 同じ素材のPhase変更でも現在位置を使う。通過済みの位置は補完しない。
        const bool isAtEntry = (event.TimeBasis == LucianEventTime::ClipRatio) ?
            std::abs(event.Time - clipRatio) <= 1.0e-6f :
            event.Time == 0.0f && (event.Phase.has_value() || isActionStart);
        if (!isAtEntry)
        {
            continue;
        }
        m_EventFired[index] = true;
        EmitActionEvent(event);
    }
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

void LucianActionController::DispatchActionEvents(float previousPhaseSeconds)
{
    if (!m_Character.IsAlive() || m_Character.m_AnimationController.IsPreviewing()) return;

    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return;

    float currentPhaseSeconds = GetCurrentPhaseElapsedSeconds();
    const float stepSeconds = currentPhaseSeconds - previousPhaseSeconds;
    if (stepSeconds <= 0.0f) return;

    if (phase->End == LucianPhaseEnd::Animation || phase->End == LucianPhaseEnd::Time)
    {
        for (const auto& [recordedPhase, phaseSeconds] : m_EventPhaseDurations)
        {
            if (recordedPhase == m_ActionPhase && currentPhaseSeconds + 1.0e-6f >= phaseSeconds)
            {
                currentPhaseSeconds = phaseSeconds;
            }
        }
    }
    const Animator::PlaybackStep& playbackStep = m_Character.m_AnimationController.GetPlaybackStep();
    const double clipAdvance = std::min(playbackStep.AdvanceClipRatio,
        playbackStep.RequestedClipAdvance * std::max(static_cast<double>(currentPhaseSeconds - previousPhaseSeconds) / stepSeconds, 0.0));
    const bool isLooping = m_Character.m_AnimationController.IsLooping(m_Character.m_AnimationController.GetAnimationState());
    std::vector<std::pair<double, std::size_t>> due;
    for (std::size_t index = 0; index < m_EventDefinitions.size(); ++index)
    {
        const LucianActionEventDefinition& event = m_EventDefinitions[index];
        if ((event.Phase && *event.Phase != m_ActionPhase) || (m_EventFired[index] && event.Repeat == LucianEventRepeat::Once))
        {
            continue;
        }
        if (event.TimeBasis != LucianEventTime::ClipRatio)
        {
            const std::optional<float> seconds = GetEventPhaseSeconds(event);
            if (seconds && *seconds > previousPhaseSeconds && *seconds <= currentPhaseSeconds)
            {
                due.emplace_back((*seconds - previousPhaseSeconds) / stepSeconds, index);
            }
            continue;
        }
        if (playbackStep.AdvanceClipRatio <= 0.0 || playbackStep.RequestedClipAdvance <= 0.0)
        {
            continue;
        }
        double offset = static_cast<double>(event.Time) - playbackStep.StartClipRatio;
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
            due.emplace_back(offset / playbackStep.RequestedClipAdvance, index);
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

// ===== 終了 =====

void LucianActionController::EndActionEvents(bool isKeepingRunCameraShot)
{
    StopEventSounds(true);
    // 前方ダッシュから走行へ渡す運鏡だけ残す。中断時はすべて退出する。
    using ShotRelease = CameraShotPlayer::ShotRelease;
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        cameras->ReleaseShots(isKeepingRunCameraShot ? ShotRelease::ExceptRun : ShotRelease::All);
    }
    // 次のActionがすぐ別の表情を始めれば、無表情を挟まずに今の顔から移る。
    m_Character.m_Expression.Stop();
    ++m_ActionEventSerial;
    m_IsActionEventActive = false;
    m_EventDefinitions.clear();
    m_EventFired.clear();
    m_EventPhaseDurations.clear();
}

// ===== 細部 =====

// 全種類のイベントはここだけで効果を実行する。表示用 Animator はこの入口を呼ばない。
void LucianActionController::EmitActionEvent(const LucianActionEventDefinition& event)
{
    const std::string& name = event.Name;
    m_TriggeredEvents.push_back({m_ActionState, m_ActionPhase, name});
    const LucianActionEventKind kind = GetLucianActionEventKind(name);
    if (kind == LucianActionEventKind::HitboxOff)
    {
        m_Character.m_AttackColliders.EndWindow();
    }
    else if (kind == LucianActionEventKind::HitboxOn)
    {
        const LucianActionSettings* settings = GetAttackPhaseActionSettings();
        if (!settings || m_ActionPhase == LucianPhase::Landing) return;

        if (!m_Character.GetMovement().IsGrounded() && !IsAirAction(m_ActionState)) return;

        const LucianActionTable::LucianAttackShape shape = LucianActionTable::GetActionStateEntry(m_ActionState).AttackShape;
        if (shape == LucianActionTable::LucianAttackShape::Beam)
        {
            // 砲口が壁に埋まって撃てなかったときは、冷却も始めない。
            if (!m_Character.m_DroneBeam ||
                !m_Character.m_DroneBeam->Fire(m_Character.m_ActionSettings.DroneBeamShot, m_Character.m_Drone)) return;

            m_DroneBeamCooldownRemainingSeconds = settings->CooldownSeconds;
        }
        // 判定の形・命中記録・軌跡は LucianAttackColliders が決める。
        m_Character.m_AttackColliders.OpenWindow(shape, *settings);
    }
    else if (kind == LucianActionEventKind::Shockwave)
    {
        if (m_Character.IsActionPresentationActive()) return;

        m_Character.m_AttackColliders.FireShockwave(m_ActionState);
    }
    else if (kind == LucianActionEventKind::Afterimage)
    {
        if (m_Character.IsActionPresentationActive()) return;

        m_Character.StartAfterimages();
    }
    else if (kind == LucianActionEventKind::Shake)
    {
        if (m_Character.IsActionPresentationActive()) return;

        if (const auto cameras = CameraManager::GetInstance()) cameras->RequestShake(HitStrength::Medium);
    }
    else if (kind == LucianActionEventKind::AirHop)
    {
        m_IsAirAttackHopRequested = true;
    }
    else if (kind == LucianActionEventKind::Effect)
    {
        const std::string effectName(GetLucianActionEventResourceName(name));
        const std::uint64_t phaseSerial = event.Phase.has_value() ? m_PhaseSerial : 0;
        m_StartedEffects.push_back({effectName, event.Offset, m_ActionEventSerial, phaseSerial, event.Attach, event.LingerSeconds});
    }
    else if (kind == LucianActionEventKind::Camera)
    {
        if (m_Character.IsActionPresentationActive()) return;

        if (const auto cameras = CameraManager::GetInstance())
        {
            // 続けて弾いた分では運鏡を始めない。
            if (m_ActionState == ActionState::JustParry && !m_IsParryShotEnabled) return;

            // ジャストパリィの運鏡は、弾いた敵も画面に収める。
            std::optional<DirectX::SimpleMath::Vector3> focusTarget;
            if (m_ActionState == ActionState::JustParry)
            {
                if (const CharacterBase* enemy = m_Character.FindJustEvadeTarget(m_ParriedEnemyId, LucianCharacter::EvadeTarget::Exact))
                {
                    const BoundingCapsule& capsule = enemy->GetMovement().GetCapsule();
                    focusTarget = (capsule.StartPoint + capsule.EndPoint) * 0.5f;
                }
            }
            cameras->StartShotByName(GetLucianActionEventResourceName(name), nullptr, m_ActionState == ActionState::DashForward, focusTarget);
        }
    }
    else if (kind == LucianActionEventKind::Expression)
    {
        const std::map<std::string, LucianExpressionSettings, std::less<>>& expressions = m_Character.GetActionSettings().Expressions;
        const auto expression = expressions.find(GetLucianActionEventResourceName(name));
        if (expression != expressions.end())
        {
            m_Character.m_Expression.Play(expression->second);
        }
    }
    else if (kind == LucianActionEventKind::Footstep)
    {
        m_Character.QueueFootstep(GetLucianActionEventResourceName(name), event.FootstepDust);
    }
    else if (kind == LucianActionEventKind::Sound)
    {
        if (m_Character.IsActionPresentationActive()) return;

        // 反撃は剣が当たった時だけ鳴らす。
        if (m_IsWarpSlashActive) return;

        const std::string sound(GetLucianActionEventResourceName(name));
        const auto sounds = SoundManager::GetInstance();
        if (!sounds) return;
        const auto loopDefault = event.Phase ? SoundPlayback::UntilPhaseEnd : SoundPlayback::UntilActionEnd;
        const auto playback = ResolvePlayback(event.Playback, sounds->IsLooping(sound), loopDefault);
        if (playback == SoundPlayback::OneShot)
        {
            sounds->PlayOneShot(sound);
            return;
        }

        auto source = std::make_unique<AudioSource>();
        if (!source->Play(sound)) return;
        // 同じ動作が続いても、再生済みの単発音を溜めない。
        std::erase_if(m_ActiveEventSounds, [](const EventSound& active) { return active.Source->IsFinished(); });
        m_ActiveEventSounds.push_back({std::move(source), playback == SoundPlayback::UntilPhaseEnd});
    }
}

// Phase 切替時は BeginActionEvents(false)、Action 終了時は EndActionEvents() から呼ぶ。
void LucianActionController::StopEventSounds(bool isStoppingAllSounds)
{
    // Action終了時は全て、Phaseの切替時はPhaseに属する音だけを止める。
    for (EventSound& eventSound : m_ActiveEventSounds)
    {
        if (eventSound.Source && (isStoppingAllSounds || eventSound.IsPhaseOwned))
        {
            eventSound.Source->Stop();
        }
    }
    // 全停止なら全件、Phase切替ならPhaseに属する音の記録だけを一覧から消す。
    std::erase_if(m_ActiveEventSounds, [isStoppingAllSounds](const EventSound& eventSound) { return isStoppingAllSounds || eventSound.IsPhaseOwned; });
}

bool LucianActionController::HasRemainingHitbox() const
{
    for (std::size_t index = 0; index < m_EventDefinitions.size(); ++index)
    {
        const bool isHitboxOn = GetLucianActionEventKind(m_EventDefinitions[index].Name) == LucianActionEventKind::HitboxOn;
        if (isHitboxOn && !m_EventFired[index]) return true;
    }
    return false;
}

// Action開始時に確定した長さで、現在のPhaseを起点とする秒数へ変換する。
std::optional<float> LucianActionController::GetEventPhaseSeconds(const LucianActionEventDefinition& event) const
{
    if (event.TimeBasis == LucianEventTime::ClipRatio) return std::nullopt;

    if (event.Phase && *event.Phase != m_ActionPhase) return std::nullopt;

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
        if (phase == m_ActionPhase)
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
