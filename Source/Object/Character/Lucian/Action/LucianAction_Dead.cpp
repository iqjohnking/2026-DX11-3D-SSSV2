/// @file
/// @brief 死亡時に操作と衝突を止め、上昇、淡化、音と粒子の演出を進める。

#include "Object/Character/Lucian/LucianCharacter.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "Audio/SoundManager.h"

using namespace DirectX::SimpleMath;

void LucianCharacter::OnDeath()
{
    SetInputEnabled(false);
    m_ActionController.OnDeath();
    UpdateHurtAndEvadeColliders();
    // 物体はステージの再初期化まで残し、死亡した体で移動を塞がない。
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->IsEnabled = false;
    }
    m_JustEvadeMessageRemainingSeconds = 0.0f;
    m_PostEvadeInvincibilityRemainingSeconds = 0.0f;
    m_IsParryChainActive = false;
    m_HitInvincibilityRemainingSeconds = 0.0f;
    m_ActionEffects.Stop();
    m_LockOn.Clear();
    m_Drone.StopFiring();
    m_AttackColliders.Close();

    const LucianActionPhaseSettings& phase = m_ActionSettings.Dead.Phases.front();
    AnimationTransitionSettings transition = m_AnimationController.GetTransitionSettings(
        m_AnimationController.GetDisplayAnimationState(), phase.Animation);
    transition.StartMode = AnimationTransitionStartMode::Immediate;
    transition.IsCurrentPosePreserved = true;
    transition.TargetStartClipRatio = phase.Playback.StartClipRatio;
    if (!m_AnimationController.RestartTransition(phase.Animation, transition)) return;
    // 音と粒子は、倒れた直後の停止が明けてから出す。
    m_IsDeathPresentationPending = true;

    m_DeathStartPosition = GetWorldPosition();
    m_DeathElapsedSeconds = 0.0f;
    m_NextDeathEmissionSeconds = m_DeathSettings.EmissionInterval;
    const float clipRange = phase.Playback.StopClipRatio - phase.Playback.StartClipRatio;
    const float clipSeconds = m_AnimationController.GetFullClipSeconds(phase.Animation) * clipRange;
    m_DeathDurationSeconds = std::max({phase.DurationSeconds, clipSeconds, transition.BlendSeconds});
    m_DeathOpacity = 1.0f;
}

void LucianCharacter::UpdateDeathPresentation(float deltaTime)
{
    if (m_DeathOpacity <= 0.0f) return;

    if (std::exchange(m_IsDeathPresentationPending, false))
    {
        if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
        {
            sounds->PlayOneShot("LucianDeath");
        }
        if (m_DeathEffect)
        {
            m_DeathEffect->Play(Vector3::Transform(m_DeathSettings.EffectOffset, GetWorldMatrix()));
        }
    }

    m_DeathElapsedSeconds = std::min(m_DeathElapsedSeconds + deltaTime, m_DeathDurationSeconds);
    const float progress = m_DeathElapsedSeconds / m_DeathDurationSeconds;
    const LucianActionPhaseSettings& phase = m_ActionSettings.Dead.Phases.front();
    const float riseProgress = progress * progress * (3.0f - 2.0f * progress);
    SetWorldPosition(m_DeathStartPosition + Vector3::Up * (phase.RiseHeight * riseProgress));

    m_AnimationController.Update(deltaTime);
    UpdateHitReaction(deltaTime);
    UpdateSecondaryMotion(deltaTime);
    UpdateWeapons(deltaTime);

    const float fadeStart = m_DeathSettings.FadeStartRatio;
    m_DeathOpacity = std::clamp((1.0f - progress) / (1.0f - fadeStart), 0.0f, 1.0f);
    if (m_DeathEffect)
    {
        m_DeathEffect->SetPosition(Vector3::Transform(m_DeathSettings.EffectOffset, GetWorldMatrix()));
        constexpr int kMaxEmissionsPerUpdate = 64;
        int emissionCount = 0;
        while (m_NextDeathEmissionSeconds < m_DeathSettings.EmissionSeconds && m_NextDeathEmissionSeconds <= m_DeathElapsedSeconds &&
            emissionCount < kMaxEmissionsPerUpdate)
        {
            m_DeathEffect->Emit();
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
            m_DeathEffect->Stop();
        }
    }
}
