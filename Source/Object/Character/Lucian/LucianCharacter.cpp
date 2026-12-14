#include "Object/Character/Lucian/LucianCharacter.h"

#include "Graphics/Model/ModelRenderer.h"
#include "Graphics/Passes/FootprintMap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Audio/SoundManager.h"
#include "Core/PlayerHitFeedback.h"
#include "Core/JustEvadeFeedback.h"
#include "Core/SwordKillFeedback.h"

#include "Camera/Camera.h"

#include "Collision/Collider.h"
#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"
#include "Collision/HitInfo.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/AlphaDitherResolve.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Particles/ParticleManager.h"

#include "Input/InputActions.h"

#include "File/JsonData.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettingsLoader.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"
#include "Object/Character/Lucian/Equipment/LucianAfterimages.h"
#include "Object/Character/Lucian/Equipment/LucianSwordTrail.h"
#include "Object/ObjectManager.h"
#include "Object/Character/EnemyBase.h"
#include "Object/Bullet/BulletManager.h"

#include "Resource/ResourceManager.h"

#include "Object/Character/VictoryAnimationSettings.h"

namespace
{
    //constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx";
    // 画素ごとの顔の向き。元の FaceSDF_UV.png から tools/generate_face_sdf_angle.py で作る。
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_Angle.png";
    // 左スティックの倒し量がこの値より小さいと Walk、以上は Jog。速度は連続変化させない二段階。キーボードは常に 1。
    constexpr float kStickWalkMaxTilt = 0.45f;

    // 照準線に最初に当たる、self の敵の Hurt までの割合を返す。
    float FindDroneAimEnemyHitT(const CharacterBase& self, const ObjectManager& objects, const Segment& segment)
    {
        float nearestT = 1.0f;
        for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
        {
            const CharacterBase* enemy = dynamic_cast<const CharacterBase*>(object.get());
            if (!enemy || !enemy->IsAlive() || !self.IsEnemyOf(*enemy))
            {
                continue;
            }
            for (const Collider& collider : enemy->GetColliders())
            {
                if (!collider.IsEnabled || collider.type != ColliderType::Hurtbox)
                {
                    continue;
                }
                float hitT = 1.0f;
                if (IntersectSegment(segment, collider, hitT))
                {
                    nearestT = std::min(nearestT, hitT);
                }
            }
        }
        return nearestT;
    }

    // 名前の粒子効果からエフェクトを作る。失敗時は nullptr と error を返す。
    std::unique_ptr<ParticleEffect> CreateEffect(const std::string& effectName, std::string& error)
    {
        ParticleEffectData data;
        std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
        if (!ParticleEffectLoader::Load(effectName, data, error) || !effect->Initialize(data, error)) return nullptr;

        return effect;
    }


}

// 2D の区域で子機が回る平面と向き。UpdateWeapons の間だけ使う。
struct LucianCharacter::DroneOrbit2D
{
    Vector3 Direction = Vector3::Zero;
    Vector3 PlaneNormal = Vector3::Up;
    // スティック入力中か連続射撃中だけ環軌道へ出る。
    bool IsOnOrbit = false;
};

// ===== 準備 =====

// 最大体力は Initialize で設定ファイルから設定する。
LucianCharacter::LucianCharacter(BulletManager& bullets, const EnemyManager& enemies)
    : PlayableCharacterBase(1), m_AttackColliders(*this), m_ActionController(*this), m_LockOn(*this, enemies),
    m_Bullets(bullets), m_Enemies(enemies), m_Drone(bullets)
{
}

bool LucianCharacter::Initialize(std::string& error)
{
    // ----- 設定ファイルを読む -----
    // 調整値は設定ファイルだけから読む。読めない場合は Lucian を作成しない。
    LucianCharacterData data;
    LucianAnimationDefinitionSet animationDefinitions;
    if (!LucianDataLoader::LoadCharacter(data, error) || !LucianDataLoader::LoadAnimationDefinitions(animationDefinitions, error))
    {
        return false;
    }
    if (!GetMovement().SetSettings(data.Movement) || !SetAnimationDefinitions(animationDefinitions) ||
        !SetActionSettings(data.ActionSettings))
    {
        error = "Lucian movement, action or animation settings are invalid.";
        return false;
    }
    m_LockOn.SetSettings(data.LockOn);
    m_LockFraming = data.LockFraming;
    m_JustEvadeSettings = data.JustEvade;
    m_SwordSlashes.SetSettings(data.SwordSlashes);
    m_DeathSettings = data.Death;
    m_DeathEffect = CreateEffect(m_DeathSettings.Effect, error);
    if (!m_DeathEffect) return false;

    m_SwordHitEffect.reset();
    if (!data.Sword.HitEffect.empty())
    {
        m_SwordHitEffect = CreateEffect(data.Sword.HitEffect, error);
        if (!m_SwordHitEffect) return false;
    }
    m_SwordKillHitEffect.reset();
    if (!data.Sword.KillHitEffect.empty())
    {
        m_SwordKillHitEffect = CreateEffect(data.Sword.KillHitEffect, error);
        if (!m_SwordKillHitEffect) return false;
    }
    const auto initializeFootEffect = [&error](const std::string& name, std::unique_ptr<ParticleEffect>& effect)
    {
        effect = name.empty() ? nullptr : CreateEffect(name, error);
        return name.empty() || effect != nullptr;
    };
    const LucianFootContactEffectSettings& footEffects = data.FootContactEffects;
    if (!initializeFootEffect(footEffects.Landing, m_LandingFootEffect) ||
        !initializeFootEffect(footEffects.Dash, m_DashFootEffect)) return false;
    m_DashFootEffectSpacing = footEffects.DashSpacing;

    ResetMaxHealth(data.MaxHealth);
    // ----- モデルと描画資源 -----
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const SkinnedModel> model = resources->LoadSkinnedModel(kModelPath, error);
    if (!model) return false;

    std::shared_ptr<const Shader> shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!shader || !m_SkinningPalette.Initialize(error)) return false;

    std::shared_ptr<const Texture> faceSDF = resources->LoadTexture(kFaceSDFPath, error, TextureSamplingMode::Raw);
    if (!faceSDF) return false;
    std::shared_ptr<const Texture> faceMask = resources->LoadTexture(
        "assets/model/DrHeart_Lucian_SF/TEX_Body--mask_1face0body.png", error, TextureSamplingMode::Raw);
    if (!faceMask) return false;

    const int headNode = model->GetSkeleton().FindNodeIndex("Head");
    if (headNode < 0)
    {
        error = "Lucian skeleton is missing the Head node required for Face SDF.";
        return false;
    }
    const int leftHandNode = model->GetSkeleton().FindNodeIndex("Hand.L");
    if (leftHandNode < 0)
    {
        error = "Lucian skeleton is missing the Hand.L node used to hold the drone.";
        return false;
    }
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_FaceSDFTexture = std::move(faceSDF);
    m_FaceMaskTexture = std::move(faceMask);
    m_HeadNodeIndex = headNode;
    m_LeftHandNodeIndex = leftHandNode;

    // ----- 部品の初期化 -----
    if (!m_SecondaryMotion.Initialize(*m_Model, data.Skirt, data.EarSpring, data.DroneHoldSway, data.RunLean, m_LeftHandNodeIndex, error)) return false;
    if (!m_AnimationController.Initialize(kModelPath, m_Model->GetSkeleton(), m_AnimationDefinitions, m_Playbacks, data.FootIK, error)) return false;

    if (!m_AnimationController.ValidateActionEvents(m_ActionSettings, error))
    {
        error = JsonData::DescribeError(LucianDataLoader::kCharacterPath, error);
        return false;
    }

    if (!m_Sword.Initialize(m_Model->GetSkeleton(), data.Sword, error) || !m_Drone.Initialize(data.Drone, error)) return false;

    // Actionが使う発射元を準備する。編集時の再構築も同じ処理を使う。
    if (!m_ActionEffects.Initialize(m_ActionSettings, error)) return false;
#if defined(_DEBUG)
    m_EditorFootIKSettings = data.FootIK;
#endif
    // ----- 初期姿勢と当たり判定 -----
    GetMovement().SetLocalBounds(m_Model->GetLocalBounds());
#if defined(_DEBUG)
    GetMovement().MarkAsDebugTarget();
#endif
    const StageCollisionData& stageCollision = CollisionSystem::GetInstance()->CollectStageCollision();
    GetMovement().Update(*this, stageCollision, {}, 0.0f);
    Collider body;
    body.shape = ColliderShape::Capsule;
    body.type = ColliderType::Body;
    body.capsule = GetMovement().GetCapsule();
    m_BodyColliderId = AddCollider(std::move(body)).GetId();
    Collider hurt;
    hurt.shape = ColliderShape::Capsule;
    hurt.type = ColliderType::Hurtbox;
    m_HurtColliderId = AddCollider(std::move(hurt)).GetId();
    Collider just;
    just.shape = ColliderShape::Sphere;
    just.type = ColliderType::Sensor;
    just.IsEnabled = false;
    m_JustEvadeColliderId = AddCollider(std::move(just)).GetId();
    Collider justStart;
    justStart.shape = ColliderShape::Capsule;
    justStart.type = ColliderType::Sensor;
    justStart.IsEnabled = false;
    m_JustEvadeStartColliderId = AddCollider(std::move(justStart)).GetId();
    m_AttackColliders.Initialize(data.AirHeavyShockwave);
    UpdateCombatColliders();
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetWorldTransform(), stageCollision, 0.0f);
    UpdateSecondaryMotion(0.0f);
    const Matrix headWorld = m_AnimationController.GetNodeModelMatrix(m_HeadNodeIndex) * GetWorldMatrix();
    m_Drone.SetSpawnPositionAboveHead(headWorld.Translation());
    UpdateWeapons(0.0f);

    // ----- 世界へ登録する -----
    // 軌跡は独立したオブジェクトとして世界へ登録する。後続の失敗で孤立させないよう、最後に作る。
    LucianSwordTrailStyleSet trailStyles;
    if (!LucianSwordTrailLoader::Load(trailStyles, error)) return false;

    std::shared_ptr<LucianSwordTrail> swordTrail = std::make_shared<LucianSwordTrail>();
    if (!swordTrail->Initialize(trailStyles, error)) return false;

    ObjectManager::GetInstance()->Add(swordTrail);
    m_Sword.SetTrail(swordTrail);

    // 残像も独立した半透明オブジェクト。本体の寿命と別に走るので、世界へ登録して持たせる。
    std::shared_ptr<LucianAfterimages> afterimages = std::make_shared<LucianAfterimages>();
    if (!afterimages->Initialize(m_Model, data.Afterimage, error)) return false;

    ObjectManager::GetInstance()->Add(afterimages);
    m_Afterimages = std::move(afterimages);

    // ----- 描画効果 -----
    // 描画効果の読み込み失敗では Lucian を止めず、中性値のまま続けて報告する。
    LucianRenderingSettings renderingSettings;
    std::string renderingMessage;
    if (LucianRenderingSettingsLoader::Load(renderingSettings, renderingMessage))
    {
        ApplyRenderingSettings(renderingSettings);
    }
    else
    {
        OutputDebugStringA((renderingMessage + "\n").c_str());
    }
    return true;
}

bool LucianCharacter::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (cancelled.load()) return false;

    LucianCharacterData data;
    LucianAnimationDefinitionSet animationDefinitions;
    if (!LucianDataLoader::LoadCharacter(data, error) || !LucianDataLoader::LoadAnimationDefinitions(animationDefinitions, error)) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    if (!resources->LoadSkinnedModel(kModelPath, error) || cancelled.load() ||
        !resources->LoadTexture(kFaceSDFPath, error, TextureSamplingMode::Raw) ||
        !resources->LoadTexture("assets/model/DrHeart_Lucian_SF/TEX_Body--mask_1face0body.png", error, TextureSamplingMode::Raw) ||
        !resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true)) return false;
    for (std::size_t index = 0; index < static_cast<std::size_t>(LucianAnimationState::Count); ++index)
    {
        if (cancelled.load()) return false;

        const LucianAnimationDefinition* animationDefinition = animationDefinitions.Find(static_cast<LucianAnimationState>(index));
        if (!animationDefinition)
        {
            error = "Lucian animation definition is missing.";
            return false;
        }
        if (!resources->LoadAnimationClip(kModelPath, std::string(LucianAnimationDefinitionSet::kDirectory) + animationDefinition->AnimationFile, error)) return false;
        if (!animationDefinition->MirrorAnimationFile.empty() &&
            !resources->LoadAnimationClip(kModelPath, std::string(LucianAnimationDefinitionSet::kDirectory) + animationDefinition->MirrorAnimationFile, error)) return false;
    }
    for (const LucianActionSettings& actionSettings : data.ActionSettings.GetAllActionSettings())
    {
        for (const LucianActionEventDefinition& event : actionSettings.Events)
        {
            if (!event.FootstepDust.empty() && !ParticleEffectLoader::Preload(event.FootstepDust, cancelled, error)) return false;
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Effect &&
                !ParticleEffectLoader::Preload(std::string(GetLucianActionEventResourceName(event.Name)), cancelled, error)) return false;
        }
        for (const LucianChargeLevelSettings& level : actionSettings.ChargeLevels)
        {
            if (!level.RushEffect.empty() && !ParticleEffectLoader::Preload(level.RushEffect, cancelled, error)) return false;
        }
    }
    if (!data.Sword.HitEffect.empty() && !ParticleEffectLoader::Preload(data.Sword.HitEffect, cancelled, error)) return false;
    const std::string& droneHitEffect = data.Drone.Shooting.HitEffect;
    if (!droneHitEffect.empty() && !ParticleEffectLoader::Preload(droneHitEffect, cancelled, error)) return false;
    const std::string& droneMuzzleEffect = data.Drone.Shooting.MuzzleEffect;
    if (!droneMuzzleEffect.empty() && !ParticleEffectLoader::Preload(droneMuzzleEffect, cancelled, error)) return false;

    const auto preloadFootEffect = [&cancelled, &error](const std::string& name)
    {
        return name.empty() || ParticleEffectLoader::Preload(name, cancelled, error);
    };
    const LucianFootContactEffectSettings& footEffects = data.FootContactEffects;
    return ParticleEffectLoader::Preload(data.Death.Effect, cancelled, error) &&
        preloadFootEffect(footEffects.Landing) &&
        preloadFootEffect(footEffects.Dash) &&
        LucianSword::PreloadResources(cancelled, error) && LucianSwordTrail::PreloadResources(cancelled, error) &&
        LucianAfterimages::PreloadResources(cancelled, error) &&
        LucianDrone::PreloadResources(cancelled, error);
}

void LucianCharacter::OnTransformApplied()
{
    m_ActionController.ClearBufferedAction();
    m_SecondaryMotion.ResetMotion();
    OnInheritedTransformChanged();
}

void LucianCharacter::OnInheritedTransformChanged()
{
    if (!m_Model)
    {
        return;
    }
    // 無効化中の編集でも Body と装備の座標を古いままにしない。
    const StageCollisionData& stageCollision = CollisionSystem::GetInstance()->CollectStageCollision();
    GetMovement().Update(*this, stageCollision, {}, 0.0f);
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    // 編集前の IK 結果へ重ねて補正せず、同じ再生時刻の姿勢から作り直す。
    m_AnimationController.Update(0.0f);
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetWorldTransform(), stageCollision, 0.0f);
    UpdateSecondaryMotion(0.0f);
    UpdateWeapons(0.0f);
    UpdateAttackColliders();
    UpdateCombatColliders();
}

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

void LucianCharacter::SetMode(Mode mode)
{
    m_Mode = mode;
    m_ActionController.ResetCombatIdleTime();
}

#if defined(_DEBUG)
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
    if (actionSettingsSet.JustEvadeAttackLift.InvisibleSeconds < m_SwordSlashes.GetSettings().MaxSeconds)
    {
        error = "actions.JustEvadeAttack.lift.invisibleSeconds must be at least swordSlashes.maxSeconds.";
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
    if (!animationController.Initialize(kModelPath, m_Model->GetSkeleton(), animationDefinitions, playbacks, m_EditorFootIKSettings, error)) return false;

    if (!animationController.ValidateActionEvents(actionSettingsSet, error)) return false;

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
    UpdateCombatColliders();
    m_SecondaryMotion.ResetMotion();
    UpdateWeapons(0.0f);
    return true;
}
#endif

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

// ===== 開始 =====

#if defined(_DEBUG)
bool LucianCharacter::StartAnimationPreview(LucianAnimationState fromAnimation)
{
    if (!IsAlive() || !m_AnimationController.HasAnimationClip(fromAnimation)) return false;

    m_ActionController.CancelActionAndStopMovement();
    return m_AnimationController.StartPreview(fromAnimation);
}
#endif

bool LucianCharacter::BeginVictory(const VictoryAnimationSettings& settings)
{
    if (!IsAlive() || !m_AnimationController.PlayVictory(settings.Name, settings.BlendSeconds, settings.Speed)) return false;

    m_ActionController.CancelActionAndStopMovement();
    m_ActionEffects.Stop();
    m_Drone.StopFiring();
    m_LockOn.Clear();
    m_JustEvadeMessageRemainingSeconds = 0.0f;
    m_PostEvadeInvincibilityRemainingSeconds = 0.0f;
    m_HitInvincibilityRemainingSeconds = 0.0f;
    m_ActionController.StopSlowMotion();
    m_AttackColliders.ClearHitTargets();
    SetInputEnabled(false);
    SetGameplayCamera(nullptr);
    UpdateAttackColliders();
    return true;
}

// ===== 毎フレーム =====

void LucianCharacter::Update(float deltaTime)
{
    UpdateFrame(deltaTime, deltaTime);
}

// Lucian の一フレームの更新。ここは順序だけを決め、Actionの中身は LucianActionController が持つ。
// 入力 → Actionと移動 → 見た目 → 装備と当たり判定 → 子機の射撃の順に、前の結果を後が使う。
// gameDeltaTime はゲーム時間（スロー・停止の影響を受ける）。Action・移動・物理に使う。
// realDeltaTime は実時間（影響を受けない）。表示の残り時間や入力の計時に使う。
void LucianCharacter::UpdateFrame(float gameDeltaTime, float realDeltaTime)
{
    GetMovement().BeginFrame();

    // ===== 1. 前提の確認 =====
    // 時間が不正なフレームは何もしない（位置を壊さないため）。
    if (!std::isfinite(gameDeltaTime) || gameDeltaTime < 0.0f ||
        !std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;
    // 死亡中は通常移動や重力を通さず、演出だけを進める。
    if (!IsAlive())
    {
        if (m_Afterimages)
        {
            m_Afterimages->Clear();
        }
        UpdateDeathPresentation(gameDeltaTime);
        return;
    }
    // 勝利演出中も世界は動くので、決めポーズの更新だけを行う。
    if (m_AnimationController.IsVictoryPlaying())
    {
        UpdateVictory(gameDeltaTime);
        return;
    }

    // ===== 2. Actionと無関係な計時と、このフレームの準備 =====
    // 「ジャスト回避」の表示の残り時間（実時間）。
    m_JustEvadeMessageRemainingSeconds = std::max(0.0f, m_JustEvadeMessageRemainingSeconds - realDeltaTime);
    // 精密回避のスロー（実時間）。
    m_ActionController.UpdateSlowMotion(realDeltaTime);
    // Light の被弾による揺れの残り時間。
    UpdateHitReaction(gameDeltaTime);
    // このフレームの操作はここで一度だけ読み、以降はこの値を使う。
    const std::shared_ptr<InputActions> actions = InputActions::GetInstance();
    const Vector3 moveInput = actions ? actions->GetValue(InputAction::Move) : Vector3::Zero;
    // Area の切替でカメラ基準の方向が変わっても、スティックを大きく変えるまで元の移動方向を保つ。
    UpdateAreaMovementInput(moveInput, realDeltaTime);
    // 前フレームの判定窓・発生した効果の記録を消す。
    m_AttackColliders.BeginFrame();
    m_ActionController.BeginFrame();
    m_FootstepEvents.clear();
    m_HasGroundPushedOffThisFrame = false;
    m_IsRushDustActiveThisFrame = false;
    // 移動と Foot IK が使う地形の当たり判定を集める。
    const StageCollisionData& collision = CollisionSystem::GetInstance()->CollectStageCollision();

    // ===== 3. 入力とAction（Actionの処理はすべてここから LucianActionController へ入る） =====
    const bool isJustEvadingAtFrameStart = IsJustEvading();
    const Vector3 velocityBeforeMovement = GetMovement().GetVelocity();
    if (m_AnimationController.IsPreviewing())
    {
        // F3 のAnimationプレビュー中はAnimationだけを再生し、操作は受けない。
        m_AnimationController.Update(realDeltaTime);
    }
    else
    {
        // ボタンの状態を、このフレームのAction入力（方向・押下・押し続け）にまとめる。
        const LucianActionController::Input input = ReadActionInput(actions.get(), moveInput);
        // 先に「何を始めるか」を決める（回避・跳躍・攻撃・子機を掴むなど）。
        m_ActionController.HandleInput(input, gameDeltaTime, realDeltaTime);
        if (m_IsActionPresentationActive && m_PresentationAction.has_value())
        {
            m_PresentationActionResult = m_ActionController.TryStart(m_PresentationAction.value(), m_PresentationDirection);
        }
        // Actionを中断しない操作（子機の連射切替・Program・ロックオン・自爆の長押し）。
        if (!m_IsActionPresentationActive)
        {
            UpdateIndependentInput(realDeltaTime);
        }
        // 始めたActionと続いているActionを進める（終了判定・移動・Animationの切替・先行混合）。
        m_ActionController.Update(input, collision, gameDeltaTime);
        // 対象の失効を確認し、死亡・削除時は次の敵を探す。
        UpdateLockOn(realDeltaTime);
    }

    // 回避と反撃の無敵が終わった次のフレームから、追加分を実時間で数える。
    if (!isJustEvadingAtFrameStart && !IsJustEvading())
    {
        m_PostEvadeInvincibilityRemainingSeconds = std::max(0.0f, m_PostEvadeInvincibilityRemainingSeconds - realDeltaTime);
    }
    m_HitInvincibilityRemainingSeconds = std::max(0.0f, m_HitInvincibilityRemainingSeconds - realDeltaTime);

    // ===== 4. Actionの後の見た目（移動と姿勢が確定してから行う） =====
    // 体の当たり判定を移動後の位置へ合わせる。
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    const CharacterMovementComponent& movement = GetMovement();
    const Vector3 velocityAfterMovement = movement.GetVelocity();
    const float horizontalSpeed = std::hypot(velocityAfterMovement.x, velocityAfterMovement.z);
    const bool isGroundRunning = GetActionState() == ActionState::Locomotion &&
        m_AnimationController.GetAnimationState() == LucianAnimationState::Run &&
        movement.IsGrounded() && !movement.IsKnockbackActive() && !m_AnimationController.IsPreviewing() &&
        movement.GetAreaMovementSettings().Mode == AreaMovementMode::Free3D;
    const float moveTurnRadians = m_ActionController.GetMoveTurnRadiansThisFrame();
    m_SecondaryMotion.UpdateRunLean(m_AnimationController, isGroundRunning, horizontalSpeed, moveTurnRadians, gameDeltaTime);
    // 腰が傾いた姿勢から、足を地面へ合わせる。
    m_AnimationController.ApplyFootIK(movement.IsGrounded(), GetWorldTransform(), collision, gameDeltaTime);
    m_SecondaryMotion.UpdateDroneHoldSway(IsDroneHoldGripActive(), velocityBeforeMovement, velocityAfterMovement, gameDeltaTime);
    // 耳とスカートの揺れ。頭と足の最終姿勢と子機を掴んだ傾きを使う。布か骨のばねかは本機の選択値で決まる。
    UpdateSecondaryMotion(gameDeltaTime);

    // ===== 5. 装備と当たり判定（剣を先に動かしてから、その位置で判定を作る） =====
    // 剣を手か背中へ付け、子機を追従させる（DroneHold 中は左手へ）。
    const bool isPodAimAccepted = actions && IsInputEnabled() && !m_AnimationController.IsPreviewing();
    UpdateWeapons(gameDeltaTime, isPodAimAccepted ? actions->GetValue(InputAction::PodAim) : Vector3::Zero);
    // イベントの粒子エフェクト。剣に貼るものが最新の剣の姿勢に合うよう、剣の更新の後に行う。
    // プレビュー開始でActionを取り消した場合も、循環エフェクトをここで止める。
    if (!m_IsActionPresentationActive)
    {
        m_ActionEffects.Update(m_ActionController.GetStartedEffects(), m_ActionController.GetActionEventSerial(),
            m_ActionController.GetPhaseSerial(), GetWorldTransform(), m_Sword, gameDeltaTime);
    }
    // 残像は主役の確定した姿勢を借りる。再生中でなければ何もしない。
    if (m_Afterimages)
    {
        m_Afterimages->SetPose(m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld()), m_AnimationController.GetBoneMatrices(), m_Appearance.Outline);
    }
    // 攻撃判定。HitboxOn の間だけ有効。
    UpdateAttackColliders();
    // 被弾判定。回避中はジャスト回避の検出範囲に切り替える。
    UpdateCombatColliders();

    // ===== 6. 子機の射撃（このフレームの子機の位置と照準を使う） =====
    if (!m_IsActionPresentationActive && IsInputEnabled() && !m_AnimationController.IsPreviewing())
    {
        m_Drone.UpdateShooting(GetFaction(), gameDeltaTime);
    }
}

void LucianCharacter::UpdateVictory(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f || !IsAlive()) return;

    const StageCollisionData& stage = CollisionSystem::GetInstance()->CollectStageCollision();
    // 空中で触れても地形には着地させる。戦闘入力・攻撃イベント・射撃は更新しない。
    GetMovement().Update(*this, stage, {}, deltaTime);
    m_AnimationController.Update(deltaTime);
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetWorldTransform(), stage, deltaTime);
    UpdateSecondaryMotion(deltaTime);
    UpdateWeapons(deltaTime);
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    UpdateAttackColliders();
    UpdateCombatColliders();
}

LucianCharacter::ActionResult LucianCharacter::UpdateActionPresentation(const LucianActionController::Input& input,
    std::optional<ActionState> action, const Vector3& direction, float deltaTime)
{
    m_IsActionPresentationActive = true;
    m_PresentationInput = input;
    m_PresentationAction = action;
    m_PresentationDirection = direction;
    m_PresentationActionResult = ActionResult::Rejected;
    // Game が通常操作を無効にしていても、この更新内では演出の Action 要求を受ける。
    SetGameInputEnabled(true);
    UpdateFrame(deltaTime, deltaTime);
    SetGameInputEnabled(false);
    m_PresentationAction.reset();
    return m_PresentationActionResult;
}

#if defined(_DEBUG)
bool LucianCharacter::GetEditorModelBounds(BoundingBoxAABB& outBounds, Matrix& outWorld) const
{
    if (!m_Model) return false;
    outBounds = m_Model->GetLocalBounds();
    const Matrix hitWorld = m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld());
    outWorld = hitWorld * GetDroneHoldSwayOffset(hitWorld);
    return true;
}
#endif

void LucianCharacter::Draw()
{
    if (!m_Model || !m_Shader) return;

    const float deathOpacity = (IsAlive() ? 1.0f : m_DeathOpacity) * m_PresentationOpacity;
    if (deathOpacity <= 0.0f) return;

    // 剣と無人機にも同じフェードを渡し、付属物の見え方を揃える。
    const AlphaDitherParams params = ResolveCameraDitherParams(m_CameraInteraction.GetSettings(), m_AlphaDitherParams);
    const float cameraOpacity = m_CameraInteraction.GetOpacity() * deathOpacity;
    const Matrix hitWorld = m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld());
    const Matrix swayOffset = GetDroneHoldSwayOffset(hitWorld);
    const Matrix gripShakeOffset = GetDroneHoldGripShakeOffset(hitWorld);
    const Matrix modelWorld = hitWorld * swayOffset;
    if (!IsHiddenByJustEvadeAttack())
    {
        ModelDrawSettings settings;
        settings.AlphaDither = params;
        settings.CameraOpacity = cameraOpacity;
        settings.IsDoubleSided = true;
        const FaceSDFDrawData face = GetFaceSDFDrawData(modelWorld);
        const MeshRenderer* skirtMesh = m_SecondaryMotion.GetSkirtRenderMesh();
        ModelRenderer::Draw(*m_Model, *m_Shader, modelWorld, m_Appearance, settings,
            m_SkinningPalette, m_AnimationController.GetBoneMatrices(), {m_SecondaryMotion.GetSkirtMeshIndex(), skirtMesh}, face);
    }
    m_Sword.DrawCopies(m_SwordSlashes.GetActivePoses(), params, cameraOpacity);
    if (!m_SwordSlashes.IsOriginalSwordHidden())
    {
        m_Sword.Draw(params, cameraOpacity, gripShakeOffset * swayOffset);
    }
    m_Drone.Draw(params, cameraOpacity, gripShakeOffset);
}

void LucianCharacter::DrawShadow()
{
    if (!m_Model || !m_Shader) return;

    const float deathOpacity = (IsAlive() ? 1.0f : m_DeathOpacity) * m_PresentationOpacity;
    if (deathOpacity <= 0.0f) return;

    // 髪・服は両面を投影し、更新済みの骨姿勢をそのまま使う。
    const MeshRenderer* skirtMesh = m_SecondaryMotion.GetSkirtRenderMesh();
    const Matrix hitWorld = m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld());
    const Matrix swayOffset = GetDroneHoldSwayOffset(hitWorld);
    const Matrix gripShakeOffset = GetDroneHoldGripShakeOffset(hitWorld);
    if (!IsHiddenByJustEvadeAttack())
    {
        ModelRenderer::DrawShadow(*m_Model, *m_Shader, hitWorld * swayOffset,
            m_SkinningPalette, m_AnimationController.GetBoneMatrices(), {m_SecondaryMotion.GetSkirtMeshIndex(), skirtMesh}, true);
    }
    m_Sword.DrawCopiesShadow(m_SwordSlashes.GetActivePoses());
    if (!m_SwordSlashes.IsOriginalSwordHidden())
    {
        m_Sword.DrawShadow(gripShakeOffset * swayOffset);
    }
    m_Drone.DrawShadow(gripShakeOffset);
}

// ===== 終了 =====

#if defined(_DEBUG)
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

// ===== 細部 =====

bool LucianCharacter::IsDroneHoldGripActive() const
{
    return m_ActionController.GetActionState() == ActionState::DroneHold && m_Drone.IsInHand() && m_LeftHandNodeIndex >= 0;
}

Matrix LucianCharacter::GetDroneHoldSwayOffset(const Matrix& world) const
{
    return m_SecondaryMotion.GetDroneHoldSwayOffset(m_AnimationController, world, IsDroneHoldGripActive());
}

Matrix LucianCharacter::GetDroneHoldGripShakeOffset(const Matrix& hitWorld) const
{
    if (!IsDroneHoldGripActive()) return Matrix::Identity;

    // 軽い被弾で表示がずれても、子機と左手は一緒に動かす。
    return Matrix::CreateTranslation(hitWorld.Translation() - GetWorldPosition());
}

void LucianCharacter::QueueFootstep(std::string_view sound, const std::string& dust)
{
    if (m_IsActionPresentationActive && !m_PresentationInput.IsWalkRequested) return;
    m_FootstepEvents.push_back({std::string(sound), dust});
}

void LucianCharacter::HandleFootsteps(const Vector3& position, const FootprintStepSettings& settings, FootprintMap* map)
{
    if (m_FootstepEvents.empty()) return;
    if (m_AnimationController.IsPreviewing())
    {
        m_FootstepEvents.clear();
        return;
    }

    // タイトルの歩行は足跡だけを残し、足音と砂煙は出さない。
    const std::shared_ptr<SoundManager> sounds = m_IsActionPresentationActive ? nullptr : SoundManager::GetInstance();
    for (const FootstepEvent& event : m_FootstepEvents)
    {
        if (sounds)
        {
            sounds->PlayOneShot(event.Sound);
        }
        if (map)
        {
            map->AddStamp({DirectX::SimpleMath::Vector2(position.x, position.z), settings.Radius, settings.Strength});
        }
        if (m_IsActionPresentationActive)
        {
            continue;
        }

        if (ParticleEffect* dust = m_ActionEffects.FindFootstepDust(event.Dust))
        {
            EmitGroundDust(*dust, position);
        }
    }
    m_FootstepEvents.clear();
}

void LucianCharacter::OnFootprintContact(const Vector3& position, FootprintContact contact)
{
    if (m_AnimationController.IsPreviewing() || m_IsActionPresentationActive) return;

    ParticleEffect* dust = nullptr;
    switch (contact)
    {
    case FootprintContact::Landing:
        dust = m_LandingFootEffect.get();
        break;
    case FootprintContact::PushOff:
        dust = m_DashFootEffect.get();
        break;
    }
    if (dust)
    {
        EmitGroundDust(*dust, position);
    }
}

void LucianCharacter::EmitGroundDust(ParticleEffect& dust, const Vector3& position)
{
    // 水平の向きだけを使う。ローカル +Z は主役の後ろ、+Y は世界の上。
    const float yaw = GetWorldRotation().y;
    dust.SetRotation(DirectX::SimpleMath::Quaternion::CreateFromAxisAngle(Vector3::Up, yaw));

    // 接地で決まった高さを基準に、凹みと同じ XZ の面に合わせる。縁で真下に面がなければ接地位置を使う。
    const float radius = GetMovement().GetCapsule().Radius;
    const StageCollisionData& collision = CollisionSystem::GetInstance()->CollectStageCollision();
    EnvironmentSurfaceQuery::SurfaceHit surface;
    if (EnvironmentSurfaceQuery::CastDown(collision, position, position.y + radius, position.y - radius, surface))
    {
        dust.EmitAt(surface.Position);
    }
    else
    {
        dust.EmitAt(position);
    }
}

void LucianCharacter::UpdateSecondaryMotion(float deltaTime)
{
    const Matrix world = m_ActionController.GetSpinAttackLeanWorld(GetWorldMatrix());
    m_SecondaryMotion.Update(m_AnimationController, world, GetWorldScale(), IsDroneHoldGripActive(), deltaTime);
}

void LucianCharacter::GetActionHints(std::vector<ActionHint>& outHints) const
{
    const std::shared_ptr<InputActions> actions = InputActions::GetInstance();
    const Vector3 moveInput = actions ? actions->GetValue(InputAction::Move) : Vector3::Zero;
    m_ActionController.GetActionHints(ReadActionInput(actions.get(), moveInput), outHints);
}

LucianCharacter::ActionResult LucianCharacter::TryStartAction(ActionState actionState, const DirectX::SimpleMath::Vector3& direction)
{
    return m_ActionController.TryStart(actionState, direction);
}

LucianActionController::Input LucianCharacter::ReadActionInput(const InputActions* input, const Vector3& moveInput) const
{
    if (m_IsActionPresentationActive) return m_PresentationInput;

    LucianActionController::Input result;
    if (!IsInputEnabled() || !input) return result;

    result.Direction = GetMoveDirection(moveInput);
    result.IsDashHeld = input->IsDown(InputAction::Dash);
    // 浅いスティックは Walk 扱い。Dash 中と走行を引き継いでいる間は走行を維持する。
    const float moveTilt = moveInput.Length();
    const bool isStickWalk = moveTilt > 0.0f && moveTilt < kStickWalkMaxTilt && !result.IsDashHeld && !m_ActionController.HasRunIntent();
    result.IsWalkRequested = input->IsDown(InputAction::Walk) || isStickWalk;
    result.IsDashPressed = input->IsPressed(InputAction::Dash);
    result.IsJumpPressed = input->IsPressed(InputAction::Jump);
    result.IsJumpHeld = input->IsDown(InputAction::Jump);
    result.IsLightAttackPressed = input->IsPressed(InputAction::LightAttack);
    result.IsHeavyAttackPressed = input->IsPressed(InputAction::HeavyAttack);
    result.IsLightAttackHeld = input->IsDown(InputAction::LightAttack);
    result.IsHeavyAttackHeld = input->IsDown(InputAction::HeavyAttack);
    return result;
}

void LucianCharacter::UpdateAreaMovementInput(const Vector3& input, float deltaTime)
{
    if (!IsInputEnabled() || !IsAlive() || input.LengthSquared() <= 1.0e-6f)
    {
        m_DirectionHoldRemaining = 0.0f;
        m_LastMoveInput = Vector3::Zero;
        m_LastMoveDirection = Vector3::Zero;
        return;
    }
    m_DirectionHoldRemaining = std::max(0.0f, m_DirectionHoldRemaining - deltaTime);
    if (m_DirectionHoldRemaining > 0.0f)
    {
        Vector3 direction = input;
        direction.Normalize();
        Vector3 held = m_HeldMoveInput;
        held.Normalize();
        const float dot = std::clamp(direction.Dot(held), -1.0f, 1.0f);
        if (std::acos(dot) > DirectX::XMConvertToRadians(GetMovement().GetAreaMovementSettings().DirectionHoldBreakAngleDegrees))
        {
            m_DirectionHoldRemaining = 0.0f;
        }
    }
    m_LastMoveInput = input;
    m_LastMoveDirection = GetLocomotionMoveDirection(GetMoveDirection(input));
}

Vector3 LucianCharacter::GetMoveDirection(const Vector3& input) const
{
    if (!IsInputEnabled() || !IsAlive()) return Vector3::Zero;

    return GetMovement().ConstrainAreaDirection(BuildMoveDirection(input));
}

Vector3 LucianCharacter::GetLocomotionMoveDirection(const Vector3& inputDirection) const
{
    // 操作を止めているタイトルでも、演出から渡された歩行方向は使う。
    if (!IsAlive() || (!IsInputEnabled() && !m_IsActionPresentationActive)) return Vector3::Zero;

    const CharacterMovementComponent& movement = GetMovement();
    if (m_DirectionHoldRemaining > 0.0f && !movement.GetAreaMovementSettings().RailPathPoints.empty())
    {
        const Vector3 position = GetWorldPosition();
        const Vector3 forward = movement.GetRailPathDirection(position, 1.0f);
        const Vector3 backward = movement.GetRailPathDirection(position, -1.0f);
        const float forwardAmount = m_HeldMoveDirection.Dot(forward);
        const float backwardAmount = m_HeldMoveDirection.Dot(backward);
        if (std::max(forwardAmount, backwardAmount) <= 1.0e-6f)
        {
            return inputDirection;
        }
        return (forwardAmount >= backwardAmount) ? forward : backward;
    }
    const Vector3 direction = (m_DirectionHoldRemaining > 0.0f) ? m_HeldMoveDirection : inputDirection;
    return movement.ConstrainAreaDirection(direction);
}

Vector3 LucianCharacter::BuildMoveDirection(const Vector3& input) const
{
    const AreaMovementSettings& area = GetMovement().GetAreaMovementSettings();
    if (!area.RailPathPoints.empty())
    {
        return GetMovement().GetRailPathDirection(GetWorldPosition(), input.x);
    }
    if (area.Mode == AreaMovementMode::SideAxis && area.IsSideAxisHorizontalInputEnabled)
    {
        return area.MoveAxis * input.x;
    }
    if (area.Mode != AreaMovementMode::Free3D)
    {
        return {input.x, 0.0f, input.z};
    }
    Vector3 forward(0.0f, 0.0f, 1.0f);
    if (const std::optional<float> movementYaw = GetGameplayMovementYaw())
    {
        // カメラの追従遅れで LookAt が傾いても、移動の左右を曲げない。
        // 俯角を使わず、真下に近い視点でも水平の基準を保つ。
        forward = {std::sin(*movementYaw), 0.0f, std::cos(*movementYaw)};
    }
    else if (const Camera* camera = GetGameplayCamera())
    {
        forward = camera->GetTarget() - camera->GetPosition();
        forward.y = 0.0f;
        if (forward.LengthSquared() > 1.0e-6f)
        {
            forward.Normalize();
        }
        else
        {
            forward = Vector3(0.0f, 0.0f, 1.0f);
        }
    }
    return forward * input.z + Vector3(forward.z, 0.0f, -forward.x) * input.x;
}

// 排他Actionと独立した装備操作・対話・ロックオン。
void LucianCharacter::UpdateIndependentInput(float deltaTime)
{
    if (!IsInputEnabled())
    {
        UpdateSelfDestructInput(false, false, deltaTime);
        return;
    }
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return;

    if (input->IsPressed(InputAction::PodFireToggle))
    {
        m_Drone.TryToggleContinuousFire();
    }
    if (input->IsPressed(InputAction::PodProgram))
    {
        m_Drone.TryFireProgram();
    }
    if (input->IsPressed(InputAction::Interact))
    {
        TryInteract();
    }
    std::optional<DirectX::SimpleMath::Vector2> switchDirection;
    if (GetMovement().GetAreaMovementSettings().Mode == AreaMovementMode::Free3D && GetLockOnTargetPosition().has_value())
    {
        switchDirection = input->GetLockTargetSwitchDirection(m_LockOn.GetSettings().SwitchStickDeadZone);
    }
    if (input->IsPressed(InputAction::CameraReset))
    {
        m_LockOn.Clear();
    }
    else if (switchDirection.has_value())
    {
        TryChangeLockOnTarget(*switchDirection);
    }
    else if (input->IsPressed(InputAction::LockOn))
    {
        TryToggleLockOn();
    }
    UpdateSelfDestructInput(input->IsDown(InputAction::SelfDestruct), input->IsReleased(InputAction::SelfDestruct), deltaTime);
}

void LucianCharacter::UpdateLockOn(float realDeltaTime)
{
    const bool hasTargetExpired = m_LockOn.Update(GetGameplayCamera(), realDeltaTime);
    if (hasTargetExpired)
    {
        m_ActionController.ClearBufferedAction();
    }
}

std::optional<Vector3> LucianCharacter::GetLockOnTargetPosition() const
{
    return m_LockOn.GetTargetPosition();
}

std::optional<Vector3> LucianCharacter::GetLockOnCandidatePosition() const
{
    if (!IsAlive() || !IsInputEnabled()) return std::nullopt;
    return m_LockOn.GetCandidatePosition(GetGameplayCamera());
}

LucianCharacter::ActionResult LucianCharacter::TryInteract()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    // 未実装。所属シーンから近くの対話・操作対象を探し、その対象へ要求する。
    return ActionResult::NotImplemented;
}

LucianCharacter::ActionResult LucianCharacter::TryToggleLockOn()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    const bool hasChanged = m_LockOn.Toggle(GetGameplayCamera());
    if (hasChanged)
    {
        return ActionResult::Started;
    }
    return ActionResult::Rejected;
}

LucianCharacter::ActionResult LucianCharacter::TryChangeLockOnTarget(const DirectX::SimpleMath::Vector2& switchDirection)
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    const bool hasChanged = m_LockOn.ChangeTarget(switchDirection, GetGameplayCamera());
    if (hasChanged)
    {
        return ActionResult::Started;
    }
    return ActionResult::Rejected;
}

void LucianCharacter::UpdateSelfDestructInput(bool isHeld, bool isReleased, float deltaTime)
{
    (void)isHeld;
    (void)isReleased;
    (void)deltaTime;
    // 未実装。長押し成立時に TryStartAction(SelfDestruct) を一度だけ要求する。
}

// 反撃の判定を閉じる。必要なら浮遊を解除してから、対象の記録を消す。
void LucianCharacter::EndJustEvadeAttackLaunch(bool isReleasingEnemies)
{
    m_AttackColliders.Close();
    HitTargetRecord& lifted = m_AttackColliders.GetLiftedTargets();
    if (isReleasingEnemies)
    {
        for (std::uint64_t id : lifted.GetIds())
        {
            if (CharacterBase* target = dynamic_cast<CharacterBase*>(ObjectManager::GetInstance()->FindObject(id)))
            {
                target->StopLift();
            }
        }
    }
    lifted.Clear();
}

void LucianCharacter::StartAfterimages()
{
    if (!m_Afterimages) return;

    // 前・後・左・右は、主役がいま向いている水平方向が基準。
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, GetWorldMatrix());
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return;

    forward.Normalize();
    m_Afterimages->Begin(m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld()), forward);
}

void LucianCharacter::UpdateAttackColliders()
{
    // 溜め段階で変わる攻撃も含め、現在のActionが与える攻撃を使う。
    m_AttackColliders.Update(m_ActionController.GetActiveAttack(), GetWorldTransform(), GetMovement().GetCapsule(),
        m_Sword, m_SwordSlashes.IsOriginalSwordHidden(), m_ActionSettings);
}

bool LucianCharacter::IsJustEvading() const
{
    const ActionState state = m_ActionController.GetActionState();
    return state == ActionState::JustEvade || state == ActionState::JustEvadeAttack || state == ActionState::AirJustEvadeAttack;
}

bool LucianCharacter::HasJustEvadeCounterTarget(bool isAirCounter) const
{
    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    const std::shared_ptr<CollisionSystem> collision = CollisionSystem::GetInstance();
    if (!objects || !collision) return false;

    Collider area;
    area.type = ColliderType::Hitbox;
    LucianAttackColliders::SetCounterAreaShape(area, isAirCounter, GetWorldPosition(), GetMovement().GetCapsule(), m_ActionSettings);
    const Vector3 center = area.GetCenter();
    for (const std::shared_ptr<ObjectBase>& object : objects->GetObjects())
    {
        if (!object || !object->IsActive()) continue;

        for (const Collider& hurt : object->GetColliders())
        {
            if (!FindHitTarget(*object, area, hurt) || !IsColliding(area, hurt)) continue;

            const Vector3 target = hurt.GetCenter();
            if (isAirCounter)
            {
                float hitT = 1.0f;
                if (collision->RaycastStage({center, target}, hitT) && hitT < 1.0f) continue;
            }
            else if (IsBlockedByStage(target))
            {
                continue;
            }
            return true;
        }
    }
    return false;
}

void LucianCharacter::UpdateCombatColliders()
{
    const BoundingCapsule& capsule = GetMovement().GetCapsule();
    const ActionState actionState = m_ActionController.GetActionState();
    // 回避は最短の長さの間だけ無敵。伸ばした分は通常どおり被弾する。
    const bool isDashInvincible = IsAlive() && !m_AnimationController.IsPreviewing() && m_ActionController.IsDashInvincible();
    const bool canJustEvade = actionState == ActionState::DashForward || actionState == ActionState::DashBackward ||
        ((actionState == ActionState::AirDashForward || actionState == ActionState::AirDashBackward) &&
            !m_ActionSettings.AirJustEvadeAttack.Phases.empty());
    const bool isEvadeProtected = IsJustEvading() || m_PostEvadeInvincibilityRemainingSeconds > 0.0f ||
        m_HitInvincibilityRemainingSeconds > 0.0f;
    if (Collider* hurt = FindCollider(m_HurtColliderId))
    {
        hurt->capsule = capsule;
        // 溜めきった重攻撃の詰め寄りの間も無敵（振りに入ったら戻る）。
        hurt->IsEnabled = IsAlive() && !m_AnimationController.IsPreviewing() && !isDashInvincible && !isEvadeProtected &&
            !m_ActionController.IsHeavyRushing();
    }
    // 回避中の無敵時間だけ、精密回避の範囲を有効にする。
    if (Collider* just = FindCollider(m_JustEvadeColliderId))
    {
        just->sphere = {(capsule.StartPoint + capsule.EndPoint) * 0.5f, capsule.Radius * m_JustEvadeSettings.RadiusScale};
        just->IsEnabled = canJustEvade && isDashInvincible;
    }
    if (Collider* justStart = FindCollider(m_JustEvadeStartColliderId))
    {
        const std::optional<BoundingCapsule>& startCapsule = m_ActionController.GetDashStartCapsule();
        justStart->IsEnabled = canJustEvade && isDashInvincible && startCapsule.has_value();
        if (justStart->IsEnabled)
        {
            justStart->capsule = *startCapsule;
        }
    }
}

void LucianCharacter::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    for (std::size_t index = 0; index < events.size(); ++index)
    {
        const CollisionEvent& event = events[index];
        if (event.OwnColliderId == m_JustEvadeStartColliderId)
        {
            const EnemyBase* enemy = dynamic_cast<const EnemyBase*>(event.Other);
            responses[index].IsAccepted = enemy && IsEnemyOf(*enemy) && enemy->IsJustEvadeAttackStart(event.OtherColliderId);
            responses[index].Priority = 1;
            continue;
        }
        if (event.OwnColliderId != m_JustEvadeColliderId)
        {
            continue;
        }
        const CharacterBase* attacker = dynamic_cast<const CharacterBase*>(event.Other);
        // 集合外の弾は提出側で敵味方を絞る。通常の接触は敵キャラクターだけを受ける。
        responses[index].IsAccepted = event.OtherCollider.type == ColliderType::Hitbox &&
            (!event.Other || (attacker && IsEnemyOf(*attacker)));
        responses[index].Priority = 1; // Just 通知を通常の命中より先に処理する。
    }
}

void LucianCharacter::OnTriggerEnter(const CollisionEvent& event)
{
    const bool isStartSensor = event.OwnColliderId == m_JustEvadeStartColliderId;
    if ((!isStartSensor && event.OwnColliderId != m_JustEvadeColliderId) || event.OtherCollider.type != ColliderType::Hitbox) return;
    if (isStartSensor && (!m_ActionController.GetDashStartCapsule().has_value() || !m_ActionController.IsDashInvincible())) return;

    const std::uint64_t actionId = m_ActionController.GetActionInstanceId();
    // 一回の回避で複数の弾に触れても、成功演出・イベントは一度だけ。
    if (m_LastJustEvadeActionInstanceId == actionId) return;

    // 同じ回避で同時に触れた別の攻撃は記録しない。
    if (!event.Other)
    {
        m_Bullets.RecordJustEvade(event.OtherColliderId, GetId(), m_JustEvadeSettings.IsEvadedAttackIgnored);
    }
    else if (m_JustEvadeSettings.IsEvadedAttackIgnored)
    {
        if (EnemyBase* enemy = dynamic_cast<EnemyBase*>(event.Other))
        {
            enemy->IgnoreEvadedAttack(event.OtherColliderId, GetId());
        }
    }
    m_LastJustEvadeActionInstanceId = actionId;
    m_JustEvadeMessageRemainingSeconds = m_JustEvadeSettings.MessageSeconds;
    m_PostEvadeInvincibilityRemainingSeconds = m_JustEvadeSettings.PostInvincibilitySeconds;
    m_ActionController.NotifyJustEvade();
    // 波紋は足元ではなく体の高さから広げる。
    JustEvadeFeedback::Request(GetWorldPosition() + Vector3(0.0f, 1.0f, 0.0f));
}

void LucianCharacter::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
{
    CharacterBase* character = FindHitTarget(other, ownCollider, otherCollider);
    if (!character || m_AnimationController.IsPreviewing()) return;

    using HitKind = LucianAttackColliders::HitKind;
    const Vector3 targetCenter = otherCollider.GetCenter();
    const HitKind hitKind = m_AttackColliders.GetHitKind(ownColliderId);
    const bool isAttackArea = hitKind == HitKind::Area || hitKind == HitKind::Launch;
    // 反撃の Launch：捕まえた敵を主役と同じ高さへ浮かせるだけで、攻撃は与えない。
    if (hitKind == HitKind::Launch)
    {
        HitTargetRecord& lifted = m_AttackColliders.GetLiftedTargets();
        if (lifted.Contains(other.GetId())) return;

        if (IsBlockedByStage(targetCenter)) return;

        const LucianJustEvadeAttackSettings& lift = m_ActionSettings.JustEvadeAttackLift;
        character->StartLift(lift.RiseHeight, lift.RiseSeconds, lift.EnemyFallSeconds - lift.RiseSeconds);
        lifted.Add(other.GetId());
        return;
    }

    HitTargetRecord& hitTargets = m_AttackColliders.GetHitTargets(m_ActionController.GetActionInstanceId());
    if (hitTargets.Contains(other.GetId())) return;
    if (m_ActionController.GetActionState() == ActionState::AirJustEvadeAttack && hitKind == HitKind::Area)
    {
        // 引き寄せ中の敵には、まだ連続斬りを当てない。
        if (character->GetMovement().IsPullActive()) return;

        float hitT = 1.0f;
        if (CollisionSystem::GetInstance()->RaycastStage({ownCollider.GetCenter(), targetCenter}, hitT) && hitT < 1.0f) return;
    }
    else if (IsBlockedByStage(targetCenter))
    {
        return;
    }

    hitTargets.Add(other.GetId());
    // 方向は命中時に確定する。剣は自身の前方、範囲攻撃は自身から相手への向き。
    Vector3 direction = Vector3::TransformNormal(Vector3::Forward, GetWorldMatrix());
    if (isAttackArea)
    {
        direction = targetCenter - GetWorldPosition();
    }
    else if (hitKind == HitKind::Shockwave)
    {
        // 爆発の中心から外向きに、水平へ飛ばす。
        direction = targetCenter - ownCollider.GetCenter();
        direction.y = 0.0f;
    }
    HitInfo hit = MakeHitInfo(ownCollider, otherCollider, direction);
    character->TakeHit(hit);
    // 空中重攻撃の斬撃は、空中の相手を水平の吹き飛びと同じ速さで真下へ叩き落とす。地上の相手と着地の衝撃波は通常どおり。
    if (m_ActionController.GetActionState() == ActionState::AirHeavyAttack && hitKind != HitKind::Shockwave &&
        character->IsAlive() && !character->GetMovement().IsGrounded())
    {
        character->StopLift();
        character->GetMovement().StartKnockback(Vector3(0.0f, -hit.Attack.KnockbackSpeed, 0.0f), hit.Attack.KnockbackSeconds);
    }
    const Vector3 knockbackVelocity = character->GetMovement().GetKnockbackVelocity();
    // 本体の剣を振る形は、剣の振りの向きで命中効果を出す。
    const bool isSwordSwung = hitKind == HitKind::Sword || (isAttackArea && m_AttackColliders.IsSwordSwung());
    if (isSwordSwung)
    {
        const Vector3 swing = m_Sword.GetSwingDirection();
        // 剣で倒した一撃は、太い斬痕と遠くまで飛ぶ火花に替え、画面の放射ぼかしと振りの向きの揺れを足す。
        const bool isKill = !character->IsAlive();
        EmitSwordHitEffect(ownCollider, otherCollider, swing, knockbackVelocity, isKill);
        if (isKill)
        {
            SwordKillFeedback::Request(swing);
        }
    }
    else if (isAttackArea)
    {
        // 反撃は本体の剣を振らないので、主役から敵への向きを横切る斬痕を、その向きを軸に毎回ランダムに回す。
        Vector3 toTarget = direction;
        if (toTarget.LengthSquared() <= 1.0e-6f)
        {
            toTarget = Vector3::Forward;
        }
        toTarget.Normalize();
        Vector3 across = toTarget.Cross(Vector3::Up);
        if (across.LengthSquared() <= 1.0e-6f)
        {
            across = Vector3::Right;
        }
        across.Normalize();
        static std::mt19937 s_Random(std::random_device{}());
        const float roll = std::uniform_real_distribution<float>(0.0f, DirectX::XM_2PI)(s_Random);
        across = Vector3::Transform(across, DirectX::SimpleMath::Quaternion::CreateFromAxisAngle(toTarget, roll));
        EmitSwordHitEffect(ownCollider, otherCollider, across, knockbackVelocity, false);
    }
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("robot_get_hit_01");
    }
}

void LucianCharacter::EmitSwordHitEffect(const Collider& swordCollider, const Collider& hurtCollider, const Vector3& direction,
    const Vector3& knockbackVelocity, bool isKill)
{
    ParticleEffect* effect = (isKill && m_SwordKillHitEffect) ? m_SwordKillHitEffect.get() : m_SwordHitEffect.get();
    if (!effect) return;

    // 命中位置は相手の体の中心軸上で、高さは剣身が最も近づいた所。火花は体の内側から外へ抜けて見える。
    // 軸を持たない形は相手の中心を使う。
    Vector3 position = hurtCollider.GetCenter();
    if (swordCollider.shape == ColliderShape::Capsule && hurtCollider.shape == ColliderShape::Capsule)
    {
        const Segment blade{swordCollider.capsule.StartPoint, swordCollider.capsule.EndPoint};
        const Segment axis{hurtCollider.capsule.StartPoint, hurtCollider.capsule.EndPoint};
        float bladeT = 0.0f;
        float axisT = 0.0f;
        Vector3 bladePoint;
        ClosestPtSegmentSegment(blade, axis, bladeT, axisT, bladePoint, position);
    }
    effect->SetDirection(direction);
    // 吹き飛ぶ相手に火花を置き去りにしないよう、ノックバックの速度を渡す。足す割合は各発射元の inheritVelocity。
    effect->SetVelocity(knockbackVelocity);
    effect->EmitAt(position);
}

// 壁の向こうへ判定が届いても、遮蔽物越しには命中させない。自身の位置を相手の中心の高さへ合わせて調べる。
bool LucianCharacter::IsBlockedByStage(const Vector3& targetCenter) const
{
    Segment trace;
    trace.StartPoint = GetWorldPosition();
    trace.StartPoint.y = targetCenter.y;
    trace.EndPoint = targetCenter;
    float hitT = 1.0f;
    return CollisionSystem::GetInstance()->RaycastStage(trace, hitT) && hitT < 1.0f;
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

void LucianCharacter::OnBodyPushed()
{
    // 装備の描画座標だけを同期し、Actionや攻撃イベントを再実行しない。
    UpdateWeapons(0.0f);
    UpdateAttackColliders();
}

void LucianCharacter::UpdateWeapons(float deltaTime, const Vector3& podAimInput)
{
    // ----- 子機の向きの基準 -----
    const Transform transform = GetWorldTransform();
    // 回転攻撃の間も子機は回転につられず、回転の外側の向きを基準に付いてくる。
    const float followYaw = m_ActionController.GetFollowYaw();
    const AreaMovementSettings& movement = GetMovement().GetAreaMovementSettings();
    const bool is2D = movement.Mode != AreaMovementMode::Free3D;
    const Camera* camera = GetGameplayCamera();
    // 3D の子機の付く位置は、主角の向きではなくカメラの視線を基準にする（画面の左右・手前）。
    const Vector3 view = camera ? camera->GetTarget() - camera->GetPosition() : Vector3::Zero;
    float droneYaw = followYaw;
    if (view.x * view.x + view.z * view.z > 1.0e-6f)
    {
        droneYaw = std::atan2(-view.x, -view.z);
    }
    // ----- 照準の位置を決める -----
    std::optional<Vector3> aimPosition = GetLockOnTargetPosition();
    const bool isLockedOn = aimPosition.has_value();
    std::optional<Segment> aimRay;
    DroneOrbit2D orbit;
    if (is2D)
    {
        orbit = MakeDroneOrbit2D(view, movement, followYaw, podAimInput, aimPosition);
        // 非ロック時は射線を使わず、子機の現在位置からスティック方向の遠点を狙う。機首と弾がスティック方向と平行になる。
        if (!aimPosition)
        {
            aimPosition = m_Drone.GetWorldPosition() + orbit.Direction * m_Drone.GetAimRayDistance();
        }
    }
    else if (!aimPosition && camera)
    {
        Vector3 direction = view;
        if (direction.LengthSquared() > 1.0e-6f)
        {
            direction.Normalize();
            aimRay = Segment{camera->GetPosition(), camera->GetPosition() + direction * m_Drone.GetAimRayDistance()};
            // カメラが十分上を向いているときだけ画面中央へ寄せる。
            const bool isLookingUp = direction.y >= std::sin(DirectX::XMConvertToRadians(m_Drone.GetAimPitchThresholdDegrees()));
            const float step = deltaTime / m_Drone.GetAimTransitionSeconds();
            m_DroneAimBlend = std::clamp(m_DroneAimBlend + (isLookingUp ? step : -step), 0.0f, 1.0f);
        }
    }
    if (aimRay)
    {
        const auto findHit = [this](const Segment& ray)
        {
            float stageT = 1.0f;
            CollisionSystem::GetInstance()->RaycastStage(ray, stageT);
            const float enemyT = FindDroneAimEnemyHitT(*this, *ObjectManager::GetInstance(), ray);
            return Vector3::Lerp(ray.StartPoint, ray.EndPoint, std::min(stageT, enemyT));
        };
        const Vector3 hitPosition = findHit(*aimRay);
        // 主役の正面（水平）へも射線を打ち、その命中点と画面中央の命中点を補間して切り替えの跳びを避ける。
        Vector3 origin = transform.GetPosition();
        origin.y = m_Drone.GetWorldPosition().y;
        const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(followYaw));
        const Vector3 forwardHit = findHit(Segment{origin, origin + forward * m_Drone.GetAimRayDistance()});
        aimPosition = Vector3::Lerp(forwardHit, hitPosition, m_DroneAimBlend);
    }
    // ----- 子機を動かす -----
    if (m_ActionController.GetActionState() == ActionState::DroneHold && m_LeftHandNodeIndex >= 0)
    {
        // 子機を掴むActionの間は、左手の現在位置へ飛び、届いたら手に付く。
        const Matrix handWorld = Transform::ComposeMatrix(m_AnimationController.GetNodeModelMatrix(m_LeftHandNodeIndex), GetWorldMatrix());
        m_Drone.UpdateGrab(handWorld.Translation(), transform.GetRotation().y, deltaTime, aimPosition ? &*aimPosition : nullptr);
    }
    else if (orbit.IsOnOrbit && aimPosition)
    {
        m_Drone.Update2D(transform.GetPosition(), orbit.Direction, orbit.PlaneNormal, deltaTime, *aimPosition);
    }
    else
    {
        // 2D の待機中は 3D と同じ追従で、主役の向きを基準に後方へ付く。
        m_Drone.Update(transform.GetPosition(), GetMovement().GetVelocity(), is2D ? followYaw : droneYaw, deltaTime,
            aimPosition ? &*aimPosition : nullptr);
    }
    // ----- カメラの支点と剣 -----
    UpdateDroneCameraPivot(droneYaw, is2D, isLockedOn, deltaTime);
    const Matrix characterWorld = m_ActionController.GetSpinAttackLeanWorld(transform.GetMatrix());
    m_SwordSlashes.Update(characterWorld, deltaTime, m_Sword);
    if (m_SwordSlashes.IsOriginalSwordHidden()) return;

    m_Sword.SetTrailStrength(m_AttackColliders.GetTrailStrength());
    // Animator の現在姿勢を渡す。武器側はキャラクターや入力を読み取らない。
    m_Sword.Update(
        characterWorld,
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetHandNodeIndex()),
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetBackNodeIndex()),
        IsCombatModeActive(),
        deltaTime);
}

// 2D の区域で、子機が回る平面と環軌道上の向きを決める。aimPosition はロック中の敵の位置。
LucianCharacter::DroneOrbit2D LucianCharacter::MakeDroneOrbit2D(const Vector3& view, const AreaMovementSettings& movement,
    float followYaw, const Vector3& podAimInput, const std::optional<Vector3>& aimPosition) const
{
    bool isOnOrbit2D = false;
    Vector3 screenRight = Vector3::Up.Cross(view);
    if (screenRight.LengthSquared() > 1.0e-6f)
    {
        screenRight.Normalize();
    }
    else
    {
        screenRight = Vector3::UnitX;
    }
    Vector3 planeRight = screenRight;
    Vector3 planeUp = screenRight.Cross(Vector3::Up);
    if (movement.Mode == AreaMovementMode::SideAxis || movement.Mode == AreaMovementMode::Rail)
    {
        planeRight = (movement.Mode == AreaMovementMode::Rail) ? movement.RailAxis : movement.MoveAxis;
        if (!movement.RailPathPoints.empty())
        {
            // 経路は曲がるので、いまいる区間の向きを使う。
            planeRight = GetMovement().GetRailPathDirection(GetWorldPosition(), 1.0f);
        }
        planeRight.y = 0.0f;
        if (planeRight.LengthSquared() <= 1.0e-6f)
        {
            planeRight = Vector3::UnitX;
        }
        planeRight.Normalize();
        if (planeRight.Dot(screenRight) < 0.0f)
        {
            planeRight = -planeRight;
        }
        planeUp = Vector3::Up;
    }
    const Vector3 planeNormal = planeRight.Cross(planeUp);
    const Vector3 center = m_Drone.GetOrbitCenter2D(GetWorldPosition());
    Vector3 orbitDirection = Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(followYaw));
    orbitDirection -= planeNormal * orbitDirection.Dot(planeNormal);
    if (orbitDirection.LengthSquared() <= 1.0e-6f)
    {
        orbitDirection = planeRight;
    }
    if (aimPosition)
    {
        const Vector3 toEnemy = *aimPosition - center;
        const Vector3 inPlane = toEnemy - planeNormal * toEnemy.Dot(planeNormal);
        if (inPlane.LengthSquared() > 1.0e-6f)
        {
            orbitDirection = inPlane;
        }
    }
    else
    {
        // 中心付近の揺れは無視する。押していなければ主役の正面のまま。
        const float aimDeadZone = m_Drone.GetAimDeadZone2D();
        const float aimLengthSquared = podAimInput.LengthSquared();
        if (aimLengthSquared > 1.0e-6f && aimLengthSquared >= aimDeadZone * aimDeadZone)
        {
            orbitDirection = planeRight * podAimInput.x + planeUp * podAimInput.y;
            isOnOrbit2D = true;
        }
    }
    // 環軌道へ出るのはスティック入力中か連続射撃中だけ。ロック中も撃つときだけ出る。
    isOnOrbit2D = isOnOrbit2D || m_Drone.IsContinuousFireEnabled();
    orbitDirection.Normalize();
    return {orbitDirection, planeNormal, isOnOrbit2D};
}

void LucianCharacter::UpdateDroneCameraPivot(float droneYaw, bool is2D, bool isLockedOn, float deltaTime)
{
    // 3D で子機を手放して上を向いている間だけ、支点を子機の追従位置へ寄せる。寄せ方は LucianCameraOffsets が持つ。
    const bool isCameraAimingUp = !is2D && !isLockedOn && !m_Drone.IsInHand();
    const Vector3& position = GetWorldPosition();
    m_CameraOffsets.UpdateDronePivot(m_Drone.GetCurrentFollowPosition(position, droneYaw) - position,
        isCameraAimingUp ? m_DroneAimBlend : 0.0f, m_Drone.GetAimCameraFollowSpeed(), deltaTime);
}

FaceSDFDrawData LucianCharacter::GetFaceSDFDrawData(const Matrix& modelWorld) const
{
    FaceSDFDrawData face;
    if (!m_IsFaceSDFEnabled || !m_FaceSDFTexture) return face;

    using namespace DirectX::SimpleMath;
    // V1 と同じ Head の現在姿勢から、モデルの -Z 前方・+X 右・+Y 上を求める。
    const Matrix headWorld = m_AnimationController.GetNodeModelMatrix(m_HeadNodeIndex) * modelWorld;
    Vector3 forward = Vector3::TransformNormal({0.0f, 0.0f, -1.0f}, headWorld);
    Vector3 right = Vector3::TransformNormal(Vector3::UnitX, headWorld);
    Vector3 up = Vector3::TransformNormal(Vector3::Up, headWorld);
    forward.Normalize();
    right.Normalize();
    up.Normalize();
    face.Forward = forward;
    face.Right = right;
    face.Up = up;
    face.ShadowOrigin = headWorld.Translation();
    face.Image = m_FaceSDFTexture.get();
    face.Mask = m_FaceMaskTexture.get();
    face.IsCastShadowEnabled = m_IsFaceCastShadowEnabled;
    face.ShadowSampleOffset = m_FaceShadowSampleOffset;
    return face;
}

// ノックバックは被弾Actionとして扱い、Actionと先行入力を強制的に中断する。
// 揺れだけの軽攻撃では、Actionも先行入力も維持する。
void LucianCharacter::ApplyHitReaction(const HitInfo& hit, bool isSurvived)
{
    PlayableCharacterBase::ApplyHitReaction(hit, isSurvived);
    // 軽は小さな受撃音だけ。中・重は受撃音と一定時間の無敵。画面の乱れと HUD の揺れは StageController が要求する。
    if (hit.Attack.Strength != HitStrength::None)
    {
        const bool isStrong = hit.Attack.Strength >= HitStrength::Medium;
        if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
        {
            sounds->PlayOneShot(isStrong ? "PlayerHit" : "PlayerHitLight");
        }
        if (isStrong && isSurvived)
        {
            m_HitInvincibilityRemainingSeconds = PlayerHitFeedback::Settings.InvincibleSeconds;
        }
    }
    const bool isKnockback = hit.Attack.Strength == HitStrength::Medium || hit.Attack.Strength == HitStrength::Heavy;
    if (isKnockback && GetMovement().IsKnockbackActive())
    {
        m_ActionController.OnKnockback();
    }
}

bool LucianCharacter::CanBeginVictory(const VictoryAnimationSettings& settings) const
{
    return m_AnimationController.IsVictoryAnimationAvailable(settings.Name);
}

void LucianCharacter::SetPresentationWalkEnabled(bool isEnabled)
{
    m_PresentationInput = {};
    if (!isEnabled) return;

    // タイトルのループ時に子機だけが前の終点から飛んでこないようにする。
    const float yaw = GetWorldRotation().y;
    m_Drone.SnapToFollowPosition(GetWorldPosition(), yaw);
    const Matrix rotation = Matrix::CreateRotationY(yaw);
    m_PresentationInput.Direction = Vector3::TransformNormal(Vector3::Forward, rotation);
    m_PresentationInput.IsWalkRequested = true;
}

void LucianCharacter::ResetActionPresentation(const Transform& transform)
{
    m_IsActionPresentationActive = true;
    m_PresentationInput = {};
    m_ActionController.CancelActionAndStopMovement();
    m_ActionEffects.Stop();
    SetWorldTransform(transform);
    SetMode(Mode::Combat);
}
