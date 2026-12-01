#include "Object/Character/Lucian/LucianCharacter.h"

#include <algorithm>
#include <memory>

#include "Audio/SoundManager.h"

using namespace DirectX::SimpleMath;

void LucianCharacter::OnDeath()
{
    SetInputEnabled(false);
    m_ActionController.OnDeath();
    UpdateCombatColliders();
    // 物体はステージの再初期化まで残し、死亡した体で移動を塞がない。
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->IsEnabled = false;
    }
    m_JustEvadeMessageRemainingSeconds = 0.0f;
    m_PostEvadeInvincibilityRemainingSeconds = 0.0f;
    StopEventEffects();
    m_LockOn.Clear();
    m_Drone.StopFiring();
    if (Collider* attack = FindCollider(m_SwordColliderId))
    {
        attack->IsEnabled = false;
    }

    const LucianActionPhaseSettings& phase = m_ActionSettings.Dead.Phases.front();
    AnimationTransitionSettings transition = m_AnimationController.GetTransitionSettings(
        m_AnimationController.GetDisplayAnimationState(), phase.Animation);
    transition.StartMode = AnimationTransitionStartMode::Immediate;
    transition.IsCurrentPosePreserved = true;
    transition.TargetStartClipRatio = phase.Playback.StartClipRatio;
    if (!m_AnimationController.RestartTransition(phase.Animation, transition)) return;
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("LucianDeath");
    }

    m_DeathStartPosition = GetTransform().GetPosition();
    m_DeathElapsedSeconds = 0.0f;
    m_NextDeathEmissionSeconds = m_DeathSettings.EmissionInterval;
    const float clipRange = phase.Playback.StopClipRatio - phase.Playback.StartClipRatio;
    const float clipSeconds = m_AnimationController.GetFullClipSeconds(phase.Animation) * clipRange;
    m_DeathDurationSeconds = std::max({phase.DurationSeconds, clipSeconds, transition.BlendSeconds});
    m_DeathOpacity = 1.0f;
    if (m_DeathEmitter)
    {
        m_DeathEmitter->Play(Vector3::Transform(m_DeathSettings.EffectOffset, GetTransform().GetWorldMatrix()));
    }
}

void LucianCharacter::UpdateDeathPresentation(float deltaTime)
{
    if (m_DeathOpacity <= 0.0f) return;

    m_DeathElapsedSeconds = std::min(m_DeathElapsedSeconds + deltaTime, m_DeathDurationSeconds);
    const float progress = m_DeathElapsedSeconds / m_DeathDurationSeconds;
    const LucianActionPhaseSettings& phase = m_ActionSettings.Dead.Phases.front();
    const float riseProgress = progress * progress * (3.0f - 2.0f * progress);
    GetTransform().SetPosition(m_DeathStartPosition + Vector3::Up * (phase.RiseHeight * riseProgress));

    m_AnimationController.Update(deltaTime);
    UpdateHitReaction(deltaTime);
    UpdateEarSprings(deltaTime);
    UpdateSkirt(deltaTime);
    UpdateWeapons(deltaTime);

    const float fadeStart = m_DeathSettings.FadeStartRatio;
    m_DeathOpacity = std::clamp((1.0f - progress) / (1.0f - fadeStart), 0.0f, 1.0f);
    if (m_DeathEmitter)
    {
        m_DeathEmitter->SetPosition(Vector3::Transform(m_DeathSettings.EffectOffset, GetTransform().GetWorldMatrix()));
        constexpr int kMaxEmissionsPerUpdate = 64;
        int emissionCount = 0;
        while (m_NextDeathEmissionSeconds < m_DeathSettings.EmissionSeconds && m_NextDeathEmissionSeconds <= m_DeathElapsedSeconds &&
            emissionCount < kMaxEmissionsPerUpdate)
        {
            m_DeathEmitter->Emit();
            m_NextDeathEmissionSeconds += m_DeathSettings.EmissionInterval;
            ++emissionCount;
        }
        // 大きな時間飛びや極端に短い間隔では、未発射分を翌フレームに持ち越さない。
        if (emissionCount == kMaxEmissionsPerUpdate)
        {
            m_NextDeathEmissionSeconds = m_DeathElapsedSeconds + m_DeathSettings.EmissionInterval;
        }
        if (m_DeathOpacity <= 0.0f)
        {
            m_DeathEmitter->Stop();
        }
    }
}
