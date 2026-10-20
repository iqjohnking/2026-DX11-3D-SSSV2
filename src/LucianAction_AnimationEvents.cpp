#include "LucianActionController.h"

#include "LucianCharacter.h"

// 再生側の通知を現在の動作へ渡す。表示だけの先行ブレンドは通知元にならない。
void LucianActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    if (!m_Character.IsAlive() || m_Character.m_Animation.IsPreviewing() ||
        event.PlaybackId != m_ActionPlaybackId ||
        event.PlaybackId != m_Character.m_Animation.GetPlaybackId()) return;
    // 自然終了の切替は既存の UpdateCompletion の位置を保つ。
    // Finished は他の使用者にも渡せるが、ここで時間を一フレーム早めない。
    if (event.Kind != AnimationPlaybackEventKind::Marker) return;
    switch (m_State)
    {
    case State::AttackA: HandleAttackAEvent(event); break;
    case State::AttackB: HandleAttackBEvent(event); break;
    case State::AttackC: HandleAttackCEvent(event); break;
    case State::HeavyAttack: HandleHeavyAttackEvent(event); break;
    case State::AirHeavyAttack: HandleAirHeavyAttackEvent(event); break;
    default: break;
    }
}

// 刀攻撃の共通効果。イベント位置は各 LucianAction_*.cpp で設定する。
void LucianActionController::HandleSwordAttackEvent(
    const AnimationPlaybackEvent& event,
    const LucianActionSettings& settings)
{
    if (event.Name == "HitboxOn" &&
        (m_Character.GetMovement().IsGrounded() || m_State == State::AirHeavyAttack))
        m_Character.m_Sword.EnableAttackHitbox(settings.AttackHitboxCenter, settings.AttackHitboxRadius);
    else if (event.Name == "HitboxOff")
        m_Character.m_Sword.EndAttackHitboxWindow();
}

// 途中の位置から正式再生を始めた時は、その位置の判定窓だけを復元する。
// 通過していない効果音や演出イベントを、まとめて再実行しない。
void LucianActionController::RestoreAttackHitboxWindow()
{
    const double progress = m_Character.m_Animation.GetNormalizedTime();
    if (progress <= 0.0) return;
    const LucianAnimationDefinition* animation = m_Character.m_AnimationDefinitions.Find(m_Character.m_Animation.GetState());
    if (!animation) return;
    double lastTime = -1.0;
    bool open = false;
    for (const AnimationEventMarker& marker : animation->Events)
    {
        if (marker.NormalizedTime > progress || marker.NormalizedTime < lastTime) continue;
        if (marker.Name != "HitboxOn" && marker.Name != "HitboxOff") continue;
        lastTime = marker.NormalizedTime;
        open = marker.Name == "HitboxOn";
    }
    if (open)
    {
        const LucianActionSettings* settings = GetCurrentAttackSettings();
        if (!settings) return;
        m_Character.m_Sword.EnableAttackHitbox(settings->AttackHitboxCenter, settings->AttackHitboxRadius);
    }
}

// 実際の切替・取消・死亡だけで呼ぶ。Pending 要求の保存は終了ではない。
void LucianActionController::ExitCurrentAction()
{
    m_ActionPlaybackId = 0;
    m_Character.m_Sword.DisableAttackHitbox();
    if (Collider* attack = m_Character.FindCollider(m_Character.m_SwordColliderId))
        attack->Enabled = false;
}
