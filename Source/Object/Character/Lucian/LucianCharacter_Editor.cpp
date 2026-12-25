// LucianCharacter のエディター専用の処理（設定の即時反映、モデル範囲、描画設定の取得、アニメーションのプレビュー）。
#include "Object/Character/Lucian/LucianCharacter.h"

#if defined(_DEBUG)
#include "Graphics/Model/SkinnedModel.h"

using DirectX::SimpleMath::Matrix;

bool LucianCharacter::ApplyEditorSettings(const LucianActionSettingsSet& actionSettingsSet,
    const LucianAnimationDefinitionSet& animationDefinitions, std::string& error)
{
    error.clear();
    if (!IsAlive() || !GetMovement().IsGrounded() || !m_Model)
    {
        error = "Apply settings while Lucian is alive and grounded.";
        return false;
    }
    if (!actionSettingsSet.IsValid() || !actionSettingsSet.IsCompatible(animationDefinitions))
    {
        error = "Invalid actions or incompatible animation playback. Check phases, events and cancel windows.";
        return false;
    }
    if (actionSettingsSet.JustEvadeAttackLift.InvisibleSeconds < m_PhantomSwords.GetSettings().MaxSeconds)
    {
        error = "actions.JustEvadeAttack.lift.invisibleSeconds must be at least phantomSwords.maxSeconds.";
        return false;
    }
    LucianAnimationController::PlaybackTable playbacks{};
    for (std::size_t index = 0; index < playbacks.size(); ++index)
    {
        const LucianPlaybackSettings* playback = actionSettingsSet.FindPhasePlayback(static_cast<LucianAnimationState>(index));
        if (!playback)
        {
            error = "An animation has no action playback settings.";
            return false;
        }
        playbacks[index] = *playback;
    }
    LucianActionEffects actionEffects;
    if (!actionEffects.Initialize(actionSettingsSet, error)) return false;

    LucianAnimationController animationController;
    if (!animationController.Initialize("assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx", m_Model->GetSkeleton(), animationDefinitions, playbacks, m_EditorFootIKSettings, error)) return false;

    if (!animationController.ValidateActionEvents(actionSettingsSet, error)) return false;

    if (!m_Expression.ValidateSettings(actionSettingsSet.Expressions, error)) return false;

    animationController.SetTransitions(m_AnimationController.GetTransitions());

    // 資源の準備が終わるまで現在のActionには触れない。借用先はローカル変数からメンバーへ戻す。
    m_ActionController.CancelActionAndStopMovement();
    m_ActionEffects.Stop();
    m_ActionSettings = actionSettingsSet;
    m_AnimationDefinitions = animationDefinitions;
    m_Playbacks = playbacks;
    animationController.RebindDefinitionsAndPlaybacks(m_AnimationDefinitions, m_Playbacks);
    m_AnimationController = std::move(animationController);
    m_ActionEffects = std::move(actionEffects);
    CharacterMovementComponent::Settings movement = GetMovement().GetSettings();
    movement.JumpVelocity = actionSettingsSet.JumpStart.JumpVelocity;
    GetMovement().SetSettings(movement);
    m_AttackColliders.ClearHitTargets();
    UpdateAttackColliders();
    UpdateHurtAndEvadeColliders();
    m_SecondaryMotion.ResetMotion();
    UpdateWeapons(0.0f);
    return true;
}

bool LucianCharacter::GetEditorModelBounds(BoundingBoxAABB& outBounds, Matrix& outWorld) const
{
    if (!m_Model) return false;
    outBounds = m_Model->GetLocalBounds();
    const Matrix hitWorld = m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld());
    outWorld = hitWorld * GetDroneHoldSwayOffset(hitWorld);
    return true;
}

LucianRenderingSettings LucianCharacter::GetRenderingSettings() const
{
    LucianRenderingSettings settings;
    settings.IsFaceSDFEnabled = m_IsFaceSDFEnabled;
    settings.IsFaceCastShadowEnabled = m_IsFaceCastShadowEnabled;
    settings.FaceShadowSampleOffset = m_FaceShadowSampleOffset;
    settings.FaceOutlineScale = m_FaceOutlineScale;
    settings.AlphaDither = m_AlphaDitherParams;
    return settings;
}

bool LucianCharacter::StartAnimationPreview(LucianAnimationState fromAnimation)
{
    if (!IsAlive() || !m_AnimationController.HasAnimationClip(fromAnimation)) return false;

    m_ActionController.CancelActionAndStopMovement();
    return m_AnimationController.StartPreview(fromAnimation);
}

void LucianCharacter::StopAnimationPreview()
{
    if (!IsAlive())
    {
        m_AnimationController.StopPreview(m_AnimationController.GetAnimationState());
        return;
    }
    m_ActionController.CancelActionAndStopMovement();
    m_AnimationController.StopPreview(IsCombatModeActive() ? LucianAnimationState::CombatIdle : LucianAnimationState::Idle);
}

#endif
