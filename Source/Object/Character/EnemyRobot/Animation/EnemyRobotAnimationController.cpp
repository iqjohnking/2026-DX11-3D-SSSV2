#include "Object/Character/EnemyRobot/Animation/EnemyRobotAnimationController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Resource/ResourceManager.h"

namespace
{
    bool IsValid(const EnemyRobotAnimationDefinition& settings, const char* requiredEvent = nullptr)
    {
        if (settings.AnimationFile.empty() || !std::isfinite(settings.PlaybackSpeed) || settings.PlaybackSpeed <= 0.0f ||
            !std::isfinite(settings.BlendSeconds) || settings.BlendSeconds < 0.0f)
        {
            return false;
        }
        for (const AnimationEventMarker& event : settings.Events)
        {
            if (!std::isfinite(event.ClipRatio) || event.ClipRatio < 0.0 ||
                event.ClipRatio > 1.0 || event.Name.empty()) return false;
        }
        return !requiredEvent || std::any_of(settings.Events.begin(), settings.Events.end(),
            [requiredEvent](const AnimationEventMarker& event) { return event.Name == requiredEvent; });
    }
}

bool EnemyRobotAnimationController::Initialize(
    const std::string& modelPath, const Skeleton& skeleton, const EnemyRobotAnimationDefinitionSet& settings,
    bool isMelee, std::string& error)
{
    error.clear();
    EnemyRobotAnimationController next;
    if (!IsValid(settings.Idle) || !IsValid(settings.Walk) || !IsValid(settings.WalkBack) ||
        !IsValid(settings.Run) || !IsValid(settings.Shoot, "ShootEnd") ||
        !IsValid(settings.Damage, "DamageEnd") || !IsValid(settings.Death, "DeathRemove"))
    {
        error = "Robot animation settings are invalid or required action events are missing.";
        return false;
    }
    if (isMelee && !IsValid(settings.ElectricDischarge, "Discharge"))
    {
        error = "Robot animation animations.ElectricDischarge is invalid.";
        return false;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const std::string directory = EnemyRobotAnimationDefinitionSet::kDirectory;
    next.m_IdleClip = resources->LoadAnimationClip(modelPath, directory + settings.Idle.AnimationFile, error);
    if (!next.m_IdleClip) return false;

    next.m_WalkClip = resources->LoadAnimationClip(modelPath, directory + settings.Walk.AnimationFile, error);
    if (!next.m_WalkClip) return false;

    next.m_WalkBackClip = resources->LoadAnimationClip(modelPath, directory + settings.WalkBack.AnimationFile, error);
    if (!next.m_WalkBackClip) return false;

    next.m_RunClip = resources->LoadAnimationClip(modelPath, directory + settings.Run.AnimationFile, error);
    if (!next.m_RunClip) return false;

    next.m_ShootClip = resources->LoadAnimationClip(modelPath, directory + settings.Shoot.AnimationFile, error);
    if (!next.m_ShootClip) return false;

    if (isMelee)
    {
        next.m_ElectricDischargeClip = resources->LoadAnimationClip(modelPath, directory + settings.ElectricDischarge.AnimationFile, error);
        if (!next.m_ElectricDischargeClip) return false;
    }

    next.m_DamageClip = resources->LoadAnimationClip(modelPath, directory + settings.Damage.AnimationFile, error);
    if (!next.m_DamageClip) return false;

    next.m_DeathClip = resources->LoadAnimationClip(modelPath, directory + settings.Death.AnimationFile, error);
    if (!next.m_DeathClip) return false;

    if (!next.m_Animator.Initialize(skeleton))
    {
        error = "Robot skeleton is invalid.";
        return false;
    }
    next.m_Definitions = settings;
    next.m_State = State::Idle;
    next.m_Animator.Play(next.m_IdleClip, settings.Idle.IsLooping, settings.Idle.PlaybackSpeed, 0.0f, settings.Idle.Events);
    *this = std::move(next);
    return true;
}

void EnemyRobotAnimationController::TransitionTo(State state, bool isRestart)
{
    if (m_State == state && !isRestart) return;

    const EnemyRobotAnimationDefinition* definition = m_Definitions.Find(state);
    if (!definition) return;

    std::shared_ptr<const AnimationClip> clip;
    switch (state)
    {
    case State::Idle: clip = m_IdleClip; break;
    case State::Walk: clip = m_WalkClip; break;
    case State::WalkBack: clip = m_WalkBackClip; break;
    case State::Run: clip = m_RunClip; break;
    case State::Shoot: clip = m_ShootClip; break;
    case State::ElectricDischarge: clip = m_ElectricDischargeClip; break;
    case State::Damage: clip = m_DamageClip; break;
    case State::Death: clip = m_DeathClip; break;
    }
    if (!clip) return;

    m_State = state;
    const EnemyRobotAnimationDefinition& settings = *definition;
    const bool isFreezeSource = state == State::Damage || state == State::Death;
    m_Animator.BlendTo(clip, settings.BlendSeconds, isFreezeSource, Animator::BlendCurve::Linear,
        settings.IsLooping, settings.PlaybackSpeed, 0.0f, settings.Events);
}
