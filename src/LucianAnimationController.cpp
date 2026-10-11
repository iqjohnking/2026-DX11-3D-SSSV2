#include "LucianAnimationController.h"

#include <utility>
#include "ResourceManager.h"

namespace
{
    using State = LucianAnimationController::State;
    struct AnimationDefinition
    {
        const char* Name;
        const char* FileName;
        bool Loop;
        float Speed;
    };
    // State の順序に対応する。Walk は V1 同様に Jog 素材を低速再生する。
    constexpr AnimationDefinition kAnimations[] =
    {
        {"Idle", "DX11_Lucian_SF_Idel_Anim.fbx", true, 1.0f},
        {"CombatIdle", "DX11_Lucian_SF_Sword_Idle_Anim.fbx", true, 1.0f},
        {"Walk", "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx", true, 0.6f},
        {"Jog", "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx", true, 1.2f},
        {"Run", "DX11_Lucian_SF_RunFast_Anim.fbx", true, 1.0f},
        {"RunTurn180", "DX11_Lucian_SF_RunTurnL180_Anim.fbx", false, 1.5f},
        {"DashForward", "DX11_Lucian_SF_DashFoward_Anim.fbx", false, 1.0f},
        {"DashBackward", "DX11_Lucian_SF_DashBackward_Anim.fbx", false, 1.0f},
        {"AttackA", "DX11_Lucian_SF_Sword_Regular_A_Anim.fbx", false, 1.0f},
        {"AttackARecovery", "DX11_Lucian_SF_Sword_Regular_A_Rec_Anim.fbx", false, 1.0f},
        {"AttackB", "DX11_Lucian_SF_Sword_Regular_B_Anim.fbx", false, 1.0f},
        {"AttackBRecovery", "DX11_Lucian_SF_Sword_Regular_B_Rec_Anim.fbx", false, 1.0f},
        {"AttackC", "DX11_Lucian_SF_Sword_Regular_C_Anim.fbx", false, 1.0f},
        {"JumpStart", "DX11_Lucian_SF_NinjaJump_Start_Anim.fbx", false, 1.0f},
        {"AirIdle", "DX11_Lucian_SF_NinjaJump_Idle_Loop_Anim.fbx", true, 1.0f},
        {"Land", "DX11_Lucian_SF_NinjaJump_Land_Anim.fbx", false, 1.0f},
    };
    static_assert(std::size(kAnimations) == LucianAnimationController::kStateCount);

    bool IsValid(State state)
    {
        return static_cast<std::size_t>(state) < LucianAnimationController::kStateCount;
    }
}

bool LucianAnimationController::Initialize(const std::string& modelPath, const Skeleton& skeleton, std::string& error)
{
    error.clear();
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> clips;
    const auto resources = ResourceManager::GetInstance();
    for (std::size_t i = 0; i < kStateCount; ++i)
    {
        const std::string path = std::string("assets/model/DrHeart_Lucian_SF/") + kAnimations[i].FileName;
        clips[i] = resources->LoadAnimationClip(modelPath, path, error);
        if (!clips[i])
        {
            error = std::string("Lucian animation ") + kAnimations[i].Name + ": " + error;
            return false;
        }
    }
    if (!m_Animator.Initialize(skeleton))
    {
        error = "Lucian skeleton is invalid.";
        return false;
    }
    m_Clips = std::move(clips);
    return PlayStateImmediately(State::Idle);
}

void LucianAnimationController::Update(float deltaTime)
{
    m_Animator.Update(deltaTime);
}

bool LucianAnimationController::TransitionTo(State state, float blendSeconds)
{
    if (!HasState(state)) return false;
    if (state == m_State) return true;
    m_Animator.BlendTo(GetClip(state), blendSeconds, GetLooping(state), GetPlaybackSpeed(state));
    m_State = state;
    return true;
}

bool LucianAnimationController::PlayStateImmediately(State state)
{
    if (!HasState(state)) return false;
    m_Animator.Play(GetClip(state), GetLooping(state), GetPlaybackSpeed(state));
    m_State = state;
    return true;
}

bool LucianAnimationController::HasState(State state) const
{
    return GetClip(state) != nullptr;
}

std::shared_ptr<const AnimationClip> LucianAnimationController::GetClip(State state) const
{
    return IsValid(state) ? m_Clips[static_cast<std::size_t>(state)] : nullptr;
}

const char* LucianAnimationController::GetStateName(State state)
{
    return IsValid(state) ? kAnimations[static_cast<std::size_t>(state)].Name : "Unknown";
}

bool LucianAnimationController::GetLooping(State state)
{
    return IsValid(state) && kAnimations[static_cast<std::size_t>(state)].Loop;
}

float LucianAnimationController::GetPlaybackSpeed(State state)
{
    return IsValid(state) ? kAnimations[static_cast<std::size_t>(state)].Speed : 1.0f;
}

float LucianAnimationController::GetDurationSeconds(State state) const
{
    const auto clip = GetClip(state);
    return clip && clip->TicksPerSecond > 0.0
        ? static_cast<float>(clip->Duration / (clip->TicksPerSecond * GetPlaybackSpeed(state))) : 0.0f;
}
