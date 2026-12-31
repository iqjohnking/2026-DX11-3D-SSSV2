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
    bool hasElectricDischarge, bool hasJumpKick, std::string& error)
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
    if (hasElectricDischarge && !IsValid(settings.ElectricDischarge, "Discharge"))
    {
        error = "Robot animation animations.ElectricDischarge is invalid.";
        return false;
    }
    if (hasJumpKick && (!IsValid(settings.JumpKick, "Takeoff") || !IsValid(settings.JumpKickLand)))
    {
        error = "Robot animation animations.JumpKick or JumpKickLand is invalid.";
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

    if (hasElectricDischarge)
    {
        next.m_ElectricDischargeClip = resources->LoadAnimationClip(modelPath, directory + settings.ElectricDischarge.AnimationFile, error);
        if (!next.m_ElectricDischargeClip) return false;
    }

    if (hasJumpKick)
    {
        next.m_JumpKickClip = resources->LoadAnimationClip(modelPath, directory + settings.JumpKick.AnimationFile, error);
        if (!next.m_JumpKickClip) return false;

        next.m_JumpKickLandClip = resources->LoadAnimationClip(modelPath, directory + settings.JumpKickLand.AnimationFile, error);
        if (!next.m_JumpKickLandClip) return false;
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

    std::shared_ptr<const AnimationClip> clip = FindClip(state);
    if (!clip) return;

    m_State = state;
    const EnemyRobotAnimationDefinition& settings = *definition;
    const bool isFreezeSource = state == State::Damage || state == State::Death;
    m_Animator.BlendTo(clip, settings.BlendSeconds, isFreezeSource, Animator::BlendCurve::Linear,
        settings.IsLooping, settings.PlaybackSpeed, 0.0f, settings.Events);
}

std::shared_ptr<const AnimationClip> EnemyRobotAnimationController::FindClip(State state) const
{
    switch (state)
    {
    case State::Idle: return m_IdleClip;
    case State::Walk: return m_WalkClip;
    case State::WalkBack: return m_WalkBackClip;
    case State::Run: return m_RunClip;
    case State::Shoot: return m_ShootClip;
    case State::ElectricDischarge: return m_ElectricDischargeClip;
    case State::JumpKick: return m_JumpKickClip;
    case State::JumpKickLand: return m_JumpKickLandClip;
    case State::Damage: return m_DamageClip;
    case State::Death: return m_DeathClip;
    }
    return nullptr;
}

float EnemyRobotAnimationController::GetEventSeconds(State state, std::string_view name) const
{
    const EnemyRobotAnimationDefinition* definition = m_Definitions.Find(state);
    const std::shared_ptr<const AnimationClip> clip = FindClip(state);
    if (!definition || !clip || clip->TicksPerSecond <= 0.0) return 0.0f;

    for (const AnimationEventMarker& event : definition->Events)
    {
        if (event.Name == name)
        {
            return static_cast<float>(event.ClipRatio * clip->Duration / clip->TicksPerSecond / definition->PlaybackSpeed);
        }
    }
    return 0.0f;
}
