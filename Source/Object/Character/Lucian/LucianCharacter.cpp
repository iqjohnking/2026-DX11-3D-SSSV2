#include "Object/Character/Lucian/LucianCharacter.h"

#include "Graphics/Model/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include "Collision/Collider.h"
#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"

#include "Graphics/Material/AlphaDitherResolve.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Particles/ParticleEffectLoader.h"

#include "Input/InputActions.h"

#include "File/JsonData.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettingsLoader.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"
#include "Object/Character/Lucian/Effects/LucianAfterimages.h"
#include "Object/Character/Lucian/Effects/LucianSwordTrail.h"
#include "Object/ObjectManager.h"
#include "Object/Bullet/BulletManager.h"

#include "Resource/ResourceManager.h"

namespace
{
    //constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx";
    // 画素ごとの顔の向き。元の FaceSDF_UV.png から tools/generate_face_sdf_angle.py で作る。
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_Angle.png";

    // 名前の粒子効果からエフェクトを作る。失敗時は nullptr と error を返す。
    std::unique_ptr<ParticleEffect> CreateEffect(const std::string& effectName, std::string& error)
    {
        ParticleEffectData data;
        std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
        if (!ParticleEffectLoader::Load(effectName, data, error) || !effect->Initialize(data, error)) return nullptr;

        return effect;
    }
}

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
    m_PhantomSwords.SetSettings(data.PhantomSwords);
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
    m_Sword.DrawCopies(m_PhantomSwords.GetActivePoses(), params, cameraOpacity);
    if (!m_PhantomSwords.IsOriginalSwordHidden())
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
    m_Sword.DrawCopiesShadow(m_PhantomSwords.GetActivePoses());
    if (!m_PhantomSwords.IsOriginalSwordHidden())
    {
        m_Sword.DrawShadow(gripShakeOffset * swayOffset);
    }
    m_Drone.DrawShadow(gripShakeOffset);
}

// ===== 細部 =====

void LucianCharacter::UpdateSecondaryMotion(float deltaTime)
{
    const Matrix world = m_ActionController.GetSpinAttackLeanWorld(GetWorldMatrix());
    m_SecondaryMotion.Update(m_AnimationController, world, GetWorldScale(), IsDroneHoldGripActive(), deltaTime);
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
