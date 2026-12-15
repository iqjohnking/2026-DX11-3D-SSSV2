// LucianCharacter の設定の適用（行動・アニメーション・区域・描画・見た目）。
#include "Object/Character/Lucian/LucianCharacter.h"

#include <cstddef>

#include "Graphics/Material/AlphaDitherResolve.h"

void LucianCharacter::ApplyAppearancePreferences(const CharacterAppearancePreferences& preferences)
{
    // タイトル演出は骨の揺れに固定し、通常ゲームの本機設定は書き換えない。
    m_SecondaryMotion.SetSkirtBoneSpringEnabled(
        m_IsActionPresentationActive || preferences.IsSkirtBoneSpringEnabled);
}

bool LucianCharacter::SetActionSettings(const LucianActionSettingsSet& actionSettingsSet)
{
    if (!actionSettingsSet.IsValid() || !actionSettingsSet.IsCompatible(m_AnimationDefinitions)) return false;

    // Actionの再生方法は、素材の性質（ループなど）と矛盾してはいけない。
    for (std::size_t index = 0; index < LucianAnimationController::kAnimationStateCount; ++index)
    {
        const LucianAnimationState animationState = static_cast<LucianAnimationState>(index);
        const LucianPlaybackSettings* playback = actionSettingsSet.FindPhasePlayback(animationState);
        const LucianAnimationDefinition* animationDefinition = m_AnimationDefinitions.Find(animationState);
        if (!playback) return false;

        if (animationDefinition && !animationDefinition->IsCompatible(*playback)) return false;
    }
    m_ActionSettings = actionSettingsSet;
    for (std::size_t index = 0; index < LucianAnimationController::kAnimationStateCount; ++index)
    {
        const LucianAnimationState animationState = static_cast<LucianAnimationState>(index);
        const LucianPlaybackSettings* playback = m_ActionSettings.FindPhasePlayback(animationState);
        if (!playback) return false;

        m_Playbacks[index] = *playback;
    }
    m_AnimationController.ApplyPlaybackToAnimators();
    // 重力は Movement の設定を維持し、ジャンプ初速だけをAction設定から渡す。
    CharacterMovementComponent::Settings movementSettings = GetMovement().GetSettings();
    movementSettings.JumpVelocity = m_ActionSettings.JumpStart.JumpVelocity;
    GetMovement().SetSettings(movementSettings);
    return true;
}

bool LucianCharacter::SetAnimationDefinitions(const LucianAnimationDefinitionSet& animationDefinitions)
{
    if (!m_ActionSettings.IsCompatible(animationDefinitions)) return false;

    for (std::size_t index = 0; index < LucianAnimationController::kAnimationStateCount; ++index)
    {
        const LucianAnimationState animationState = static_cast<LucianAnimationState>(index);
        const LucianAnimationDefinition* foundDefinition = animationDefinitions.Find(animationState);
        if (!foundDefinition) return false;

        const LucianAnimationDefinition& newDefinition = *foundDefinition;
        if (!newDefinition.IsValid() || !newDefinition.IsCompatible(m_Playbacks[index])) return false;

        const LucianAnimationDefinition* currentDefinition = m_AnimationDefinitions.Find(animationState);
        if (m_AnimationController.HasAnimationClip(animationState) && (!currentDefinition || newDefinition.AnimationFile != currentDefinition->AnimationFile ||
            newDefinition.MirrorAnimationFile != currentDefinition->MirrorAnimationFile))
        {
            return false;
        }
    }
    m_AnimationDefinitions = animationDefinitions;
    m_AnimationController.ApplyPlaybackToAnimators();
    return true;
}

void LucianCharacter::ApplyAreaMovementSettings(const AreaMovementSettings& settings, bool isCameraMovementBasisChanged)
{
    CharacterMovementComponent& movement = GetMovement();
    const AreaMovementSettings& previous = movement.GetAreaMovementSettings();
    // Free3D では移動設定が同じでも、カメラが変わると入力に対応するワールド方向が変わる。
    const bool isFreeMoveBasisChanged = settings.Mode == AreaMovementMode::Free3D && isCameraMovementBasisChanged;
    if (previous == settings && !isFreeMoveBasisChanged) return;

    // 左右入力を軸に割り当てる区画が続くときは、入力を離さずに次の軸へ移れる。
    const bool isHorizontalInputContinued = previous.Mode == AreaMovementMode::SideAxis &&
        previous.IsSideAxisHorizontalInputEnabled && settings.Mode == AreaMovementMode::SideAxis &&
        settings.IsSideAxisHorizontalInputEnabled;
    movement.ApplyAreaMovementSettings(settings);
    m_DirectionHoldRemaining = 0.0f;
    if (!isHorizontalInputContinued && m_LastMoveInput.LengthSquared() > 1.0e-6f && m_LastMoveDirection.LengthSquared() > 1.0e-6f)
    {
        m_HeldMoveInput = m_LastMoveInput;
        m_HeldMoveDirection = m_LastMoveDirection;
        m_DirectionHoldRemaining = settings.DirectionHoldSeconds;
    }
}

void LucianCharacter::ApplyRenderingSettings(const LucianRenderingSettings& settings)
{
    SetFaceSDFEnabled(settings.IsFaceSDFEnabled);
    m_IsFaceCastShadowEnabled = settings.IsFaceCastShadowEnabled;
    m_FaceShadowSampleOffset = settings.FaceShadowSampleOffset;
    GetAlphaDitherParams() = settings.AlphaDither;
}

#if defined(_DEBUG)
LucianRenderingSettings LucianCharacter::GetRenderingSettings() const
{
    LucianRenderingSettings settings;
    settings.IsFaceSDFEnabled = m_IsFaceSDFEnabled;
    settings.IsFaceCastShadowEnabled = m_IsFaceCastShadowEnabled;
    settings.FaceShadowSampleOffset = m_FaceShadowSampleOffset;
    settings.AlphaDither = m_AlphaDitherParams;
    return settings;
}
#endif
