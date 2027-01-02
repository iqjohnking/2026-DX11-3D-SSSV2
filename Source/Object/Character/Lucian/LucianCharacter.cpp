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

#include "Resource/ResourceManager.h"

namespace
{
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF.fbx";
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_Angle.png";
}

// ===== 準備 =====

// 最大体力は Initialize で設定ファイルから設定する。
LucianCharacter::LucianCharacter(BulletManager& bullets, const EnemyManager& enemies)
    : PlayableCharacterBase(1),         // 仮の最大体力。Initialize で設定ファイルの値に置き換える。
      m_AttackColliders(*this),         // 攻撃判定は Lucian の Collider として登録する。
      m_ActionController(*this),        // 動作の進行で Lucian の移動・Animation・判定を操作する。
      m_Enemies(enemies),               // 同じ世界の敵。交戦の判断に使い、ロックオンにも貸す。
      m_LockOn(*this, m_Enemies),       // ロックオンは Lucian の位置から m_Enemies の候補を選ぶ。
      m_Drone(bullets)                  // 子機は撃った弾を同じ世界の弾管理に登録する。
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
    if (!GetMovement().SetSettings(data.Movement) ||
        !SetAnimationDefinitions(animationDefinitions) ||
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
    m_DeathEffect = ParticleEffectLoader::Create(m_DeathSettings.Effect, error);
    if (!m_DeathEffect) return false;

    m_SwordHitEffect.reset();
    if (!data.Sword.HitEffect.empty())
    {
        m_SwordHitEffect = ParticleEffectLoader::Create(data.Sword.HitEffect, error);
        if (!m_SwordHitEffect) return false;
    }
    m_SwordKillHitEffect.reset();
    if (!data.Sword.KillHitEffect.empty())
    {
        m_SwordKillHitEffect = ParticleEffectLoader::Create(data.Sword.KillHitEffect, error);
        if (!m_SwordKillHitEffect) return false;
    }
    m_GuardHitEffect = ParticleEffectLoader::Create(data.ActionSettings.GuardHit.HitEffect, error);
    if (!m_GuardHitEffect) return false;
    m_JustParryEffect = ParticleEffectLoader::Create(data.ActionSettings.GuardHit.ParryEffect, error);
    if (!m_JustParryEffect) return false;

    const auto initializeFootEffect = [&error](const std::string& name, std::unique_ptr<ParticleEffect>& effect)
    {
        effect = name.empty() ? nullptr : ParticleEffectLoader::Create(name, error);
        return name.empty() || effect != nullptr;
    };
    const LucianFootContactEffectSettings& footEffects = data.FootContactEffects;
    if (!initializeFootEffect(footEffects.Landing, m_LandingFootEffect) ||
        !initializeFootEffect(footEffects.Dash, m_DashFootEffect)) return false;
    m_DashFootEffectSpacing = footEffects.DashSpacing;

    ResetMaxHealth(data.MaxHealth);
    m_HitInvincibleSeconds = data.HitInvincibleSeconds;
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
    // 顔の部分が 1、体の部分が 0 のマスク。
    std::shared_ptr<const Texture> faceMask = resources->LoadTexture(
        "assets/model/DrHeart_Lucian_SF/TEX_Body_FaceMask.png", error, TextureSamplingMode::Raw);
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
    if (!m_Expression.Initialize(*m_Model, error)) return false;
    if (!m_Expression.ValidateSettings(m_ActionSettings.Expressions, error))
    {
        error = JsonData::DescribeError(LucianDataLoader::kCharacterPath, error);
        return false;
    }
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
    m_AttackColliders.Initialize(data.AirHeavyShockwave, data.SlamShockwave);
    UpdateHurtAndEvadeColliders();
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

    std::shared_ptr<LucianDroneBeam> droneBeam = std::make_shared<LucianDroneBeam>();
    if (!droneBeam->Initialize(m_ActionSettings.DroneBeamShot, error)) return false;

    ObjectManager::GetInstance()->Add(droneBeam);
    m_DroneBeam = std::move(droneBeam);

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
        !resources->LoadTexture("assets/model/DrHeart_Lucian_SF/TEX_Body_FaceMask.png", error, TextureSamplingMode::Raw) ||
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
    if (!data.Sword.KillHitEffect.empty() && !ParticleEffectLoader::Preload(data.Sword.KillHitEffect, cancelled, error)) return false;
    if (!ParticleEffectLoader::Preload(data.ActionSettings.GuardHit.HitEffect, cancelled, error) ||
        !ParticleEffectLoader::Preload(data.ActionSettings.GuardHit.ParryEffect, cancelled, error)) return false;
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
        LucianDroneBeam::PreloadResources(data.ActionSettings.DroneBeamShot, cancelled, error) &&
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
    UpdateHurtAndEvadeColliders();
}

void LucianCharacter::SetMode(Mode mode)
{
    m_Mode = mode;
    m_ActionController.ResetCombatIdleTime();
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
        if (m_DroneBeam)
        {
            m_DroneBeam->Stop();
        }
        m_Expression.Update(gameDeltaTime);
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
    const bool isEvadeOrParryAtFrameStart = IsJustEvading() || m_ActionController.IsParryProtected();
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
        // Actionを中断しない操作（子機の連射切替・ロックオン・自爆の長押し）。
        if (!m_IsActionPresentationActive)
        {
            UpdateIndependentInput(realDeltaTime);
        }
        // 始めたActionと続いているActionを進める（終了判定・移動・Animationの切替・先行混合）。
        m_ActionController.Update(input, collision, gameDeltaTime);
        // 対象の失効を確認し、死亡・削除時は次の敵を探す。
        UpdateLockOn(realDeltaTime);
    }
    // ヒットストップ中に押した操作は、再開した最初の更新だけで使う。
    m_LatchedActions.clear();
    m_PresentationHoldRemainingSeconds = std::max(0.0f, m_PresentationHoldRemainingSeconds - gameDeltaTime);

    // 回避・精密防御と反撃の無敵が終わった次のフレームから、追加分をゲーム時間で数える。
    if (!isEvadeOrParryAtFrameStart && !IsJustEvading() && !m_ActionController.IsParryProtected())
    {
        m_PostEvadeInvincibilityRemainingSeconds = std::max(0.0f, m_PostEvadeInvincibilityRemainingSeconds - gameDeltaTime);
    }
    const ActionState parryState = GetActionState();
    if (m_PostEvadeInvincibilityRemainingSeconds <= 0.0f ||
        (parryState != ActionState::JustParry && parryState != ActionState::Guard &&
        parryState != ActionState::Locomotion && parryState != ActionState::CombatIdle))
    {
        m_IsParryChainActive = false;
    }
    m_HitInvincibilityRemainingSeconds = std::max(0.0f, m_HitInvincibilityRemainingSeconds - gameDeltaTime);
    if (!IsEngaged())
    {
        m_EvadedAttacks.clear();
    }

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
    // 表情。このフレームのActionイベントが選んだ顔へ移す。
    m_Expression.Update(gameDeltaTime);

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
    UpdateHurtAndEvadeColliders();

    // ===== 6. 子機の射撃（このフレームの子機の位置と照準を使う） =====
    // 光線の構えから撃ち終わるまでは、通常の射撃を止める。
    if (!m_IsActionPresentationActive && IsInputEnabled() && !m_AnimationController.IsPreviewing() &&
        !m_ActionController.IsDroneBeamActive())
    {
        m_Drone.UpdateShooting(GetFaction(), gameDeltaTime);
    }
}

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
    if (!IsBodyHidden())
    {
        ModelDrawSettings settings;
        settings.AlphaDither = params;
        settings.CameraOpacity = cameraOpacity;
        settings.IsDoubleSided = true;
        const FaceSDFDrawData face = GetFaceSDFDrawData(modelWorld);
        const std::vector<SkinnedMeshReplacement> replacements = GetMeshReplacements();
        ModelRenderer::Draw(*m_Model, *m_Shader, modelWorld, m_Appearance, settings,
            m_SkinningPalette, m_AnimationController.GetBoneMatrices(), replacements, face);
    }
    m_Sword.DrawCopies(m_PhantomSwords.GetActivePoses(), params, cameraOpacity);
    if (!m_PhantomSwords.IsOriginalSwordHidden() && !IsJustEvadeWarping())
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
    const Matrix hitWorld = m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld());
    const Matrix swayOffset = GetDroneHoldSwayOffset(hitWorld);
    const Matrix gripShakeOffset = GetDroneHoldGripShakeOffset(hitWorld);
    if (!IsBodyHidden())
    {
        const std::vector<SkinnedMeshReplacement> replacements = GetMeshReplacements();
        ModelRenderer::DrawShadow(*m_Model, *m_Shader, hitWorld * swayOffset,
            m_SkinningPalette, m_AnimationController.GetBoneMatrices(), replacements, true);
    }
    m_Sword.DrawCopiesShadow(m_PhantomSwords.GetActivePoses());
    if (!m_PhantomSwords.IsOriginalSwordHidden() && !IsJustEvadeWarping())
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

std::vector<SkinnedMeshReplacement> LucianCharacter::GetMeshReplacements() const
{
    std::vector<SkinnedMeshReplacement> replacements;
    if (const MeshRenderer* skirtMesh = m_SecondaryMotion.GetSkirtRenderMesh())
    {
        replacements.push_back({m_SecondaryMotion.GetSkirtMeshIndex(), skirtMesh});
    }
    m_Expression.AddMeshReplacements(replacements);
    return replacements;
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
    face.OutlineScale = m_FaceOutlineScale;
    return face;
}
