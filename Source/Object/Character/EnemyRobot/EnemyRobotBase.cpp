#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

#include "Graphics/Model/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Audio/SoundManager.h"

#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Particles/ParticleEffectLoader.h"

#include "Math/MathUtil.h"

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/ObjectManager.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 転存 FBX は高さ約 239。
    constexpr float kModelScale = 0.0067f;
    const char* GetModelPath(EnemyRobotBase::Variant variant)
    {
        using Variant = EnemyRobotBase::Variant;
        switch (variant)
        {
        case Variant::Melee: return "assets/model/samgrady_mech_low_poly/converted/enemy_robot_melee_electric.fbx";
        case Variant::Ranged: return "assets/model/samgrady_mech_low_poly/converted/enemy_robot_ranged.fbx";
        case Variant::Flying: return "assets/model/samgrady_mech_low_poly/converted/enemy_robot_flying.fbx";
        // 王は遠距離の機体を色と大きさで変えて使う。
        case Variant::Boss: return "assets/model/samgrady_mech_low_poly/converted/enemy_robot_ranged.fbx";
        }
        return "";
    }
}

// ===== 初期化と外部からの編集 =====

// ===== 準備 =====

EnemyRobotBase::EnemyRobotBase(Variant variant)
    : EnemyBase(1), m_Variant(variant)
{
    Collider body;
    body.shape = ColliderShape::Capsule;
    body.type = ColliderType::Body;
    m_BodyColliderId = AddCollider(std::move(body)).GetId();
    // 受傷判定は全キャラクター共通でカプセル。命中効果の位置計算が中心軸と半径を使う。
    Collider hurt;
    hurt.shape = ColliderShape::Capsule;
    hurt.type = ColliderType::Hurtbox;
    m_HurtColliderId = AddCollider(std::move(hurt)).GetId();
}

bool EnemyRobotBase::Initialize(std::string& error)
{
    // 調整値は設定ファイルだけから読む。読めない場合はロボットを作成しない。
    EnemyRobotData data;
    EnemyRobotAnimationDefinitionSet animations;
    if (!InitializeVariant(data, error) || !EnemyRobotDataLoader::LoadAnimations(animations, error))
    {
        return false;
    }
    if (!GetMovement().SetSettings(data.Movement) || !SetActionSettings(data.Actions))
    {
        error = "Robot movement or action settings are invalid.";
        return false;
    }
    m_AnimationDefinitions = std::move(animations);
    m_Body = data.Body;
    m_ModelScale = data.ModelScale;
    m_DefaultHoverHeight = data.HoverHeightAboveGround;
    m_HoverHeight = m_DefaultHoverHeight;
    m_Tilt = data.Tilt;
    m_Waiting = data.Waiting;
    ResetMaxHealth(data.MaxHealth);
    GetMovement().SetLocalBounds({{-m_Body.Radius, 0.0f, -m_Body.Radius}, {m_Body.Radius, m_Body.Height, m_Body.Radius}});
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const char* modelPath = GetModelPath(m_Variant);
    m_Model = resources->LoadSkinnedModel(modelPath, error);
    if (!m_Model) return false;

    m_Shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!m_Shader || !m_SkinningPalette.Initialize(error)) return false;

    const Skeleton& skeleton = m_Model->GetSkeleton();
    if (!m_Animation.Initialize(modelPath, skeleton, m_AnimationDefinitions, HasElectricDischarge(m_Variant), error)) return false;

    if (!InitializeModelEffects(skeleton, error)) return false;

    ParticleEffectData explosion;
    if (!ParticleEffectLoader::Load("RobotExplosion", explosion, error) ||
        !m_DeathParticles.Initialize(explosion, error)) return false;
    // 行動は始めず、配置時の高さと Collider を同期する。
    OnTransformApplied();
    return true;
}

bool EnemyRobotBase::PreloadResources(Variant variant, const std::atomic_bool& cancelled, std::string& error)
{
    if (cancelled.load()) return false;

    EnemyRobotAnimationDefinitionSet animations;
    if (!EnemyRobotDataLoader::LoadAnimations(animations, error)) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const char* modelPath = GetModelPath(variant);
    if (!resources->LoadSkinnedModel(modelPath, error) || cancelled.load()) return false;
    if (!resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true)) return false;
    for (EnemyRobotAnimationState state : {EnemyRobotAnimationState::Idle, EnemyRobotAnimationState::Walk,
        EnemyRobotAnimationState::WalkBack, EnemyRobotAnimationState::Run, EnemyRobotAnimationState::Shoot,
        EnemyRobotAnimationState::ElectricDischarge, EnemyRobotAnimationState::Damage, EnemyRobotAnimationState::Death})
    {
        if (!HasElectricDischarge(variant) && state == EnemyRobotAnimationState::ElectricDischarge) continue;
        if (cancelled.load()) return false;

        const EnemyRobotAnimationDefinition* animation = animations.Find(state);
        if (!animation)
        {
            error = "Robot animation definition is missing.";
            return false;
        }
        const std::string animationPath = std::string(EnemyRobotAnimationDefinitionSet::kDirectory) + animation->AnimationFile;
        if (!resources->LoadAnimationClip(modelPath, animationPath, error)) return false;
    }
    return ParticleEffectLoader::Preload("RobotExplosion", cancelled, error);
}

bool EnemyRobotBase::SetActionSettings(const EnemyRobotActionSettingsSet& actions)
{
    const EnemyRobotActionSettings* settings[] =
    {
        &actions.Idle, &actions.Walk, &actions.WalkBack, &actions.Run,
        &actions.Shoot, &actions.Damaged, &actions.Dead,
    };
    for (const EnemyRobotActionSettings* action : settings)
    {
        if (!MathUtil::IsNonNegative(action->DetectionRange) || !MathUtil::IsNonNegative(action->StopDistance) ||
            !MathUtil::IsNonNegative(action->MaxSpeed) || !MathUtil::IsNonNegative(action->TurnSpeed)) return false;
    }
    m_ActionSettings = actions;
    return true;
}

void EnemyRobotBase::SetActive(bool isActive)
{
    EnemyBase::SetActive(isActive);
    if (!isActive)
    {
        GetMovement().StopPull();
        m_MoveSound.Stop();
    }
}

bool EnemyRobotBase::CanPlayPresentationAnimation(EnemyRobotAnimationState state) const
{
    // 繰り返す動作は終わらず、待機へ戻れない。
    const EnemyRobotAnimationDefinition* definition = m_AnimationDefinitions.Find(state);
    return definition && !definition->IsLooping && m_Animation.HasClip(state);
}

bool EnemyRobotBase::PlayPresentationAnimation(EnemyRobotAnimationState state)
{
    if (!IsAlive() || GetActionState() != ActionState::Idle || !CanPlayPresentationAnimation(state)) return false;

    m_Animation.TransitionTo(state, true);
    m_PresentationPlaybackId = m_Animation.GetPlaybackId();
    return true;
}

void EnemyRobotBase::SetCombatEnabled(bool isEnabled)
{
    m_IsCombatEnabled = isEnabled;
    if (!isEnabled)
    {
        GetActionController().Interrupt();
    }
}

void EnemyRobotBase::AssignArea(const AreaMovementSettings& settings, std::vector<BoundingBoxAABB> engageBounds, std::optional<float> flyingHeight)
{
    m_IsAreaAssigned = true;
    m_HoverHeight = flyingHeight.value_or(m_DefaultHoverHeight);
    m_EngageBounds = std::move(engageBounds);
    CharacterMovementComponent& movement = GetMovement();
    movement.ApplyAreaMovementSettings(settings);
    Vector3 position = GetWorldPosition();
    if (const std::optional<Vector3> point = movement.FindRailPathPoint(position))
    {
        position.x = point->x;
        position.z = point->z;
        SetWorldPosition(position);
        movement.SyncBodyPosition(*this, CollisionSystem::GetInstance()->CollectStageCollision());
        UpdateBodyAndHurtColliders();
    }
}

bool EnemyRobotBase::CanEngage(const Vector3& position) const
{
    return m_EngageBounds.empty() || std::ranges::any_of(m_EngageBounds, [&position](const BoundingBoxAABB& bounds)
    {
        return position.x >= bounds.Min.x && position.x <= bounds.Max.x &&
            position.y >= bounds.Min.y && position.y <= bounds.Max.y &&
            position.z >= bounds.Min.z && position.z <= bounds.Max.z;
    });
}

void EnemyRobotBase::OnTransformApplied()
{
    // 置き直した位置の区域で、移動設定を受け直す。
    m_IsAreaAssigned = false;
    // 初期化前は寸法が無い。Initialize が接地と判定の同期を行う。
    if (!m_Model) return;

    // 浮遊型は置いた高さのまま止め、動き出してから地形からの高さへ移る。地上型は従来通り接地を確かめる。
    CharacterMovementComponent::MoveRequest request;
    if (IsFlying())
    {
        request.VerticalVelocity = 0.0f;
    }
    GetMovement().Update(*this, CollisionSystem::GetInstance()->CollectStageCollision(), request, 0.0f);
    UpdateBodyAndHurtColliders();
}

// ===== 開始 =====

void EnemyRobotBase::StartLift(HitStrength strength, float height, float riseSeconds, float holdSeconds)
{
    EnemyBase::StartLift(strength, height, riseSeconds, holdSeconds);
    // 重くて浮かなかったときは、行動も中断しない。
    if (!GetMovement().IsLiftActive()) return;

    if (IsAlive() && GetActionState() != ActionState::Damaged)
    {
        GetActionController().OnDamaged();
    }
}

// ===== 毎フレーム =====

void EnemyRobotBase::Update(float deltaTime)
{
    GetMovement().BeginFrame();
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    const bool isMovedByCounter = IsAlive() && (GetMovement().IsLiftActive() || GetMovement().IsPullActive());
    if (!IsAlive())
    {
        GetMovement().StopLift();
        GetMovement().StopPull();
    }
    UpdateHitReaction(deltaTime);
    m_HitFlashRemaining = std::max(0.0f, m_HitFlashRemaining - deltaTime);
    // 色は被弾時に設定済み。ここでは混合率だけを切り替える。
    m_Appearance.Parameters.Flash.w = (m_HitFlashRemaining > 0.0f) ? 1.0f : 0.0f;
    m_Animation.Update(deltaTime);
    // 通知中に次の再生へ切り替わるため、今回のイベントだけをコピーして渡す。
    const std::span<const AnimationPlaybackEvent> triggered = m_Animation.GetTriggeredEvents();
    const std::vector<AnimationPlaybackEvent> events(triggered.begin(), triggered.end());
    for (const AnimationPlaybackEvent& event : events)
    {
        GetActionController().OnAnimationEvent(event);
        // 行動が別の動作へ切り替えていなければ、演出の動作から待機の動作へ戻す。
        if (event.Kind == AnimationPlaybackEventKind::Finished && event.PlaybackId == m_PresentationPlaybackId &&
            event.PlaybackId == m_Animation.GetPlaybackId() && GetActionState() == ActionState::Idle)
        {
            m_Animation.TransitionTo(EnemyRobotAnimationState::Idle);
        }
    }
    if (IsDestroyRequested()) return;

    // AI 層が次の行動を選んでから、行動層が実行する。
    if (isMovedByCounter)
    {
        GetMovement().Update(*this, CollisionSystem::GetInstance()->CollectStageCollision(), {}, deltaTime);
    }
    else
    {
        if (m_IsCombatEnabled)
        {
            UpdateAI(deltaTime);
        }
        GetActionController().Update(CollisionSystem::GetInstance()->CollectStageCollision(), deltaTime);
    }
    UpdateTilt(deltaTime);
    UpdateBodyAndHurtColliders();

    const ActionState state = GetActionState();
    const CharacterMovementComponent& movement = GetMovement();
    const Vector3 velocity = movement.GetVelocity();
    const float horizontalSpeedSquared = velocity.x * velocity.x + velocity.z * velocity.z;
    const char* soundName = nullptr;
    if (!IsFlying() && IsAlive() && movement.IsGrounded() && horizontalSpeedSquared > 1.0e-6f)
    {
        if (state == ActionState::Walk || state == ActionState::Run)
        {
            soundName = "RobotMoveForward";
        }
        else if (state == ActionState::WalkBack)
        {
            soundName = "RobotMoveBackward";
        }
    }
    if (!soundName)
    {
        m_MoveSound.Stop();
    }
    else if (state == ActionState::Run)
    {
        if (!m_MoveSound.IsPlaying(soundName))
        {
            m_MoveSound.Play(soundName);
        }
    }
    else
    {
        for (const AnimationPlaybackEvent& event : events)
        {
            if (event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "Footstep" &&
                event.PlaybackId == m_Animation.GetPlaybackId())
            {
                m_MoveSound.Play(soundName);
            }
        }
    }
}

#if defined(_DEBUG)
bool EnemyRobotBase::GetEditorModelBounds(BoundingBoxAABB& outBounds, Matrix& outWorld) const
{
    if (!m_Model) return false;
    outBounds = m_Model->GetLocalBounds();
    outWorld = GetModelWorld();
    return true;
}
#endif

void EnemyRobotBase::Draw()
{
    if (!m_Model || !m_Shader) return;

    ModelDrawSettings settings = ModelRenderer::GetObjectDrawSettings(
        m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    ModelRenderer::Draw(*m_Model, *m_Shader, GetModelWorld(), m_Appearance, settings,
        m_SkinningPalette, m_Animation.GetBoneMatrices());
}

void EnemyRobotBase::DrawShadow()
{
    if (!m_Model || !m_Shader) return;

    ModelRenderer::DrawShadow(*m_Model, *m_Shader, GetModelWorld(),
        m_SkinningPalette, m_Animation.GetBoneMatrices());
}

// ===== 細部 =====

CharacterWeight EnemyRobotBase::GetHitWeight() const
{
    const CharacterWeight weight = EnemyBase::GetHitWeight();
    return (GetActionState() == ActionState::ElectricAttack) ? std::max(weight, CharacterWeight::Medium) : weight;
}

// 閃光はどの攻撃でも出す。重さに負けた攻撃（子機の通常弾など）は閃光だけで、揺れ・吹き飛び・被弾動作を出さない。
// 致命傷では被弾動作を出さない。
void EnemyRobotBase::ApplyHitReaction(const HitInfo& hit, bool isSurvived)
{
    m_HitFlashRemaining = m_Body.HitFlashSeconds;
    const Vector3& flashColor = m_Body.HitFlashColor;
    m_Appearance.Parameters.Flash = {flashColor.x, flashColor.y, flashColor.z, 1.0f};
    if (GetHitReaction(hit.Attack.Strength, GetHitWeight()) == HitReaction::None) return;

    // 軌道の上では、吹き飛びの向きを経路の前後どちらかにそろえる。
    HitInfo adjustedHit = hit;
    const Vector3 rail = GetMovement().GetRailPathDirection(GetWorldPosition(), 1.0f);
    if (rail != Vector3::Zero)
    {
        adjustedHit.Direction = (rail.Dot(hit.Direction) >= 0.0f) ? rail : -rail;
    }
    CharacterBase::ApplyHitReaction(adjustedHit, isSurvived);

    if (!isSurvived) return;

    m_MoveSound.Stop();
    GetActionController().OnDamaged();
}

void EnemyRobotBase::OnDeath()
{
    m_MoveSound.Stop();
    // 死亡直後に判定を止め、アニメーション終了後に遅延削除する。
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->IsEnabled = false;
    }
    if (Collider* hurt = FindCollider(m_HurtColliderId))
    {
        hurt->IsEnabled = false;
    }
    m_HitFlashRemaining = 0.0f;
    // 致命傷の命中でも閃光を見せるため、ここでは混合率を 0 に戻さない。
    // ApplyHitReaction が先に閃光を設定し、残り時間 0 により次の Update で消える。
    GetActionController().OnDeath();
    if (m_DefeatListener)
    {
        m_DefeatListener(GetId());
    }
}

void EnemyRobotBase::UpdateBodyAndHurtColliders()
{
    // Lucian と同じく、押し合いと受傷の判定は移動のカプセルを写す。寸法は SetLocalBounds の一か所で決まる。
    // 判定は分け、受傷判定だけを無効にできるようにする。
    const BoundingCapsule& capsule = GetMovement().GetCapsule();
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = capsule;
    }
    if (Collider* hurt = FindCollider(m_HurtColliderId))
    {
        hurt->capsule = capsule;
        // 受傷判定だけは機体と一緒に傾ける。地形と押し合いの判定は直立のまま。
        if (m_TiltAngle != 0.0f)
        {
            const Matrix world = GetWorldMatrix();
            Vector3 right = Vector3::TransformNormal(Vector3::Right, world);
            right.Normalize();
            const Vector3 pivot = Vector3::Transform(Vector3(0.0f, m_Tilt.PivotHeight, 0.0f), world);
            const Matrix turn = Matrix::CreateFromAxisAngle(right, m_TiltAngle);
            hurt->capsule.StartPoint = pivot + Vector3::TransformNormal(capsule.StartPoint - pivot, turn);
            hurt->capsule.EndPoint = pivot + Vector3::TransformNormal(capsule.EndPoint - pivot, turn);
        }
    }
}

void EnemyRobotBase::UpdateTilt(float deltaTime)
{
    if (!IsFlying()) return;

    // 被弾・死亡中は水平へ戻す。
    float target = 0.0f;
    const ActionState state = GetActionState();
    if (IsAlive() && state != ActionState::Damaged)
    {
        if (const std::optional<float> pitch = GetAimPitch())
        {
            target = std::clamp(*pitch, -m_Tilt.MaxAngle, m_Tilt.MaxAngle);
        }
        else if (state == ActionState::Walk || state == ActionState::Run)
        {
            target = -m_Tilt.MoveAngle;
        }
        else if (state == ActionState::WalkBack)
        {
            target = m_Tilt.MoveAngle;
        }
    }
    const float step = m_Tilt.AngleSpeed * deltaTime;
    m_TiltAngle += std::clamp(target - m_TiltAngle, -step, step);
}

Matrix EnemyRobotBase::GetTiltLocal() const
{
    const Vector3 pivot(0.0f, m_Tilt.PivotHeight, 0.0f);
    return Matrix::CreateTranslation(-pivot) * Matrix::CreateRotationX(m_TiltAngle) * Matrix::CreateTranslation(pivot);
}

void EnemyRobotBase::FinishDeath()
{
    if (IsDestroyRequested()) return;

    // 本体を消した後も、発射済みの粒子は Manager 側で寿命まで残る。
    m_DeathParticles.EmitAt(GetBodyCenter());
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("RobotExplosion");
    }
    ObjectManager::GetInstance()->Remove(*this);
}

Vector3 EnemyRobotBase::GetBodyCenter() const
{
    const float height = m_Body.Height * std::abs(GetWorldScale().y);
    return GetWorldPosition() + Vector3(0.0f, height * 0.5f, 0.0f);
}

Matrix EnemyRobotBase::GetModelWorld() const
{
    // 転存 FBX は +Z が上。足元を原点に保ち、ワールドの +Y に合わせる。
    return Matrix::CreateScale(kModelScale * m_ModelScale) * Matrix::CreateRotationX(-DirectX::XM_PIDIV2) *
        GetTiltLocal() * GetHitModelWorld();
}

const StageCollisionData& EnemyRobotBase::GetStageCollision() const
{
    return CollisionSystem::GetInstance()->CollectStageCollision();
}
