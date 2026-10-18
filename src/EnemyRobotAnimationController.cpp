#include "EnemyRobotAnimationController.h"

#include <algorithm>
#include <cmath>
#include "ResourceManager.h"

EnemyRobotAnimationSettings::EnemyRobotAnimationSettings()
    : Loop(false),
      PlaybackSpeed(0.5f),
      BlendSeconds(0.08f)
{
}

// アニメーションの調整値はここで編集する。ヘッダー変更による再コンパイルを避ける。
EnemyRobotAnimations::EnemyRobotAnimations()
{
    Idle.AnimationFile = "idle_.fbx";
    Idle.Loop = true;

    Walk.AnimationFile = "walk_forward.fbx";
    Walk.Loop = true;

    WalkBack.AnimationFile = "walk_back.fbx";
    WalkBack.Loop = true;

    Run.AnimationFile = "run_.fbx";
    Run.Loop = true;

    Shoot.AnimationFile = "shooting_.fbx";
    // TODO: Shoot は発射位置の通知だけ。弾の生成は未実装。
    Shoot.Events = {{0.5, "Shoot"}, {1.0, "ShootEnd"}};

    Damage.AnimationFile = "damage_.fbx";
    // 行動側がこの通知を受けて硬直を終了する。ループでも最初の通知で終了する。
    Damage.Events = {{1.0, "DamageEnd"}};

    Death.AnimationFile = "death_.fbx";
    // 削除を予約する時刻。最終姿勢を長く見せる処理は行動側で追加する。
    Death.Events = {{1.0, "DeathRemove"}};
}

namespace
{
    bool IsValid(const EnemyRobotAnimationSettings& settings, const char* requiredEvent = nullptr)
    {
        if (settings.AnimationFile.empty() || !std::isfinite(settings.PlaybackSpeed) || settings.PlaybackSpeed <= 0.0f ||
            !std::isfinite(settings.BlendSeconds) || settings.BlendSeconds < 0.0f)
            return false;
        for (const AnimationEventMarker& event : settings.Events)
            if (!std::isfinite(event.NormalizedTime) || event.NormalizedTime < 0.0 ||
                event.NormalizedTime > 1.0 || event.Name.empty()) return false;
        return !requiredEvent || std::any_of(settings.Events.begin(), settings.Events.end(),
            [requiredEvent](const AnimationEventMarker& event) { return event.Name == requiredEvent; });
    }
}

bool EnemyRobotAnimationController::Initialize(
    const std::string& modelPath, const Skeleton& skeleton, const EnemyRobotAnimations& settings, std::string& error)
{
    if (!IsValid(settings.Idle) || !IsValid(settings.Walk) || !IsValid(settings.WalkBack) ||
        !IsValid(settings.Run) || !IsValid(settings.Shoot, "ShootEnd") ||
        !IsValid(settings.Damage, "DamageEnd") || !IsValid(settings.Death, "DeathRemove"))
    {
        error = "Robot animation settings are invalid or required action events are missing.";
        return false;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    const std::string directory = "assets/model/samgrady_mech_low_poly/converted/";
    m_IdleClip = resources->LoadAnimationClip(modelPath, directory + settings.Idle.AnimationFile, error);
    if (!m_IdleClip) return false;
    m_WalkClip = resources->LoadAnimationClip(modelPath, directory + settings.Walk.AnimationFile, error);
    if (!m_WalkClip) return false;
    m_WalkBackClip = resources->LoadAnimationClip(modelPath, directory + settings.WalkBack.AnimationFile, error);
    if (!m_WalkBackClip) return false;
    m_RunClip = resources->LoadAnimationClip(modelPath, directory + settings.Run.AnimationFile, error);
    if (!m_RunClip) return false;
    m_ShootClip = resources->LoadAnimationClip(modelPath, directory + settings.Shoot.AnimationFile, error);
    if (!m_ShootClip) return false;
    m_DamageClip = resources->LoadAnimationClip(modelPath, directory + settings.Damage.AnimationFile, error);
    if (!m_DamageClip) return false;
    m_DeathClip = resources->LoadAnimationClip(modelPath, directory + settings.Death.AnimationFile, error);
    if (!m_DeathClip) return false;
    if (!m_Animator.Initialize(skeleton))
    {
        error = "Robot skeleton is invalid.";
        return false;
    }
    m_Settings = settings;
    m_State = State::Idle;
    m_Animator.Play(m_IdleClip, settings.Idle.Loop, settings.Idle.PlaybackSpeed, 0.0f, settings.Idle.Events);
    return true;
}

void EnemyRobotAnimationController::TransitionTo(State state, bool restart)
{
    if (m_State == state && !restart) return;
    m_State = state;
    std::shared_ptr<const AnimationClip> clip;
    switch (state)
    {
    case State::Idle: clip = m_IdleClip; break;
    case State::Walk: clip = m_WalkClip; break;
    case State::WalkBack: clip = m_WalkBackClip; break;
    case State::Run: clip = m_RunClip; break;
    case State::Shoot: clip = m_ShootClip; break;
    case State::Damage: clip = m_DamageClip; break;
    case State::Death: clip = m_DeathClip; break;
    }
    const EnemyRobotAnimationSettings& settings = m_Settings.Find(state);
    const bool freezeSource = state == State::Damage || state == State::Death;
    m_Animator.BlendTo(clip, settings.BlendSeconds, freezeSource, Animator::BlendCurve::Linear,
        settings.Loop, settings.PlaybackSpeed, 0.0f, settings.Events);
}