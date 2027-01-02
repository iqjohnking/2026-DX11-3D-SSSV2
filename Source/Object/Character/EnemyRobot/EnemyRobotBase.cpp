#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

#include "Graphics/Model/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Audio/SoundManager.h"
#include "Camera/CameraManager.h"
#include "Object/Character/CharacterEvent.h"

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
}

// ===== 準備 =====

EnemyRobotBase::EnemyRobotBase(const EnemyRobotTraits& traits, std::weak_ptr<CharacterBase> target)
    : EnemyBase(1), m_Traits(traits), m_Target(std::move(target))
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

EnemyRobotBase::~EnemyRobotBase()
{
    StopAnimationEvents();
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
    for (const auto& [name, state] : kEnemyRobotAnimationNames)
    {
        if (!m_Traits.HasAnimation(state)) continue;
        const auto* definition = m_AnimationDefinitions.Find(state);
        if (!definition) continue;
        for (const AnimationEventMarker& event : definition->Events)
        {
            if (CharacterEvent::GetKind(event.Name) != CharacterEvent::Kind::Particle) continue;
            const std::string resource(CharacterEvent::Resource(event.Name));
            if (m_EventParticles.contains(resource)) continue;
            auto effect = ParticleEffectLoader::Create(resource, error);
            if (!effect) return false;
            m_EventParticles.emplace(resource, std::move(effect));
        }
    }
    m_Body = data.Body;
    m_ModelScale = data.ModelScale;
    m_Waiting = data.Waiting;
    m_Parry = data.Parry;
    m_TargetMemory.SetChaseSeconds(data.ChaseSeconds);
    m_ReturnStuckSeconds = data.ReturnStuckSeconds;
    m_ReturnArrivalDistance = data.ReturnArrivalDistance;
    m_ReturnProgressDistance = data.ReturnProgressDistance;
    ResetMaxHealth(data.MaxHealth);
    GetMovement().SetLocalBounds({{-m_Body.Radius, 0.0f, -m_Body.Radius}, {m_Body.Radius, m_Body.Height, m_Body.Radius}});
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    m_Model = resources->LoadSkinnedModel(m_Traits.ModelPath, error);
    if (!m_Model) return false;

    m_Shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!m_Shader || !m_SkinningPalette.Initialize(error)) return false;

    const Skeleton& skeleton = m_Model->GetSkeleton();
    if (!m_Animation.Initialize(m_Traits.ModelPath, skeleton, m_AnimationDefinitions,
        m_Traits.HasElectricDischarge, m_Traits.HasJumpKick, error)) return false;

    if (!InitializeModelEffects(skeleton, error)) return false;

    ParticleEffectData explosion;
    if (!ParticleEffectLoader::Load(data.DeathEffect, explosion, error) ||
        !m_DeathParticles.Initialize(explosion, error)) return false;
    // 行動は始めず、配置時の高さと Collider を同期する。
    OnTransformApplied();
    return true;
}

bool EnemyRobotBase::PreloadResources(const EnemyRobotTraits& traits, const std::string& deathEffect,
    const std::atomic_bool& cancelled, std::string& error)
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
    if (!resources->LoadSkinnedModel(traits.ModelPath, error) || cancelled.load()) return false;
    if (!resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true)) return false;
    for (const auto& [name, state] : kEnemyRobotAnimationNames)
    {
        if (!traits.HasAnimation(state)) continue;
        if (cancelled.load()) return false;

        const EnemyRobotAnimationDefinition* animation = animations.Find(state);
        if (!animation)
        {
            error = "Robot animation definition is missing.";
            return false;
        }
        for (const AnimationEventMarker& event : animation->Events)
        {
            if (CharacterEvent::GetKind(event.Name) == CharacterEvent::Kind::Particle &&
                !ParticleEffectLoader::Preload(std::string(CharacterEvent::Resource(event.Name)), cancelled, error)) return false;
        }
        const std::string animationPath = std::string(EnemyRobotAnimationDefinitionSet::kDirectory) + animation->AnimationFile;
        if (!resources->LoadAnimationClip(traits.ModelPath, animationPath, error)) return false;
    }
    return ParticleEffectLoader::Preload(deathEffect, cancelled, error);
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
        GetMovement().StopLift();
        GetMovement().StopPull();
        m_MoveSound.Stop();
        StopAnimationEvents();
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
    // 倒れた敵は行動を終えているので、待機中でなくてもよい。
    const bool isActing = IsAlive() && GetActionState() != ActionState::Idle;
    if (isActing || !CanPlayPresentationAnimation(state)) return false;

    m_Animation.TransitionTo(state, true);
    m_PresentationPlaybackId = m_Animation.GetPlaybackId();
    return true;
}

bool EnemyRobotBase::PlaceForPresentation(const Vector3& position, float yawRadians)
{
    GetActionController().Interrupt();
    GetMovement().StopAllMovement();
    m_MoveSound.Stop();
    StopAnimationEvents();
    Transform transform = GetWorldTransform();
    transform.SetPosition(position);
    transform.SetRotation(Vector3(0.0f, yawRadians, 0.0f));
    if (!SetWorldTransform(transform)) return false;

    m_Animation.TransitionTo(EnemyRobotAnimationState::Idle);
    return true;
}

void EnemyRobotBase::SetCombatEnabled(bool isEnabled)
{
    // 演出を途中で飛ばした時も、演出用の動作を戦闘へ持ち越さない。
    if (isEnabled && !m_IsCombatEnabled && IsAlive() && m_PresentationPlaybackId != 0 &&
        m_Animation.GetPlaybackId() == m_PresentationPlaybackId)
    {
        m_Animation.TransitionTo(EnemyRobotAnimationState::Idle);
    }
    m_IsCombatEnabled = isEnabled;
    if (!isEnabled)
    {
        StopAnimationEvents();
        GetActionController().Interrupt();
    }
}

void EnemyRobotBase::AssignArea(const AreaMovementSettings& settings, std::vector<BoundingBoxAABB> areaBounds, std::optional<float>)
{
    m_IsAreaAssigned = true;
    m_AreaBounds = std::move(areaBounds);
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
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, GetWorldMatrix());
    forward.y = 0.0f;
    forward.Normalize();
    m_Home = EnemyHome{position, forward};
}

void EnemyRobotBase::OnTransformApplied()
{
    // 置き直した位置の区域で、移動設定を受け直す。
    m_IsAreaAssigned = false;
    // 初期化前は寸法が無い。Initialize が接地と判定の同期を行う。
    if (!m_Model) return;

    // 浮遊型は置いた高さのまま止め、動き出してから地形からの高さへ移る。地上型は従来通り接地を確かめる。
    CharacterMovementComponent::MoveRequest request;
    if (m_Traits.IsFlying)
    {
        request.VerticalVelocity = 0.0f;
    }
    GetMovement().Update(*this, CollisionSystem::GetInstance()->CollectStageCollision(), request, 0.0f);
    UpdateBodyAndHurtColliders();
}

void EnemyRobotBase::StopAnimationEvents()
{
    if (!m_EventPlaybackId) return;
    m_EventPlaybackId = 0;
    m_EventSounds.clear();
    for (auto& [name, effect] : m_EventParticles) effect->Stop();
    if (const auto cameras = CameraManager::GetInstance())
    {
        cameras->ReleaseShots(CameraShotPlayer::ShotRelease::All, this);
    }
}

void EnemyRobotBase::PlayAnimationEvent(const AnimationPlaybackEvent& event)
{
    const auto kind = CharacterEvent::GetKind(event.Name);
    if (kind == CharacterEvent::Kind::Invalid) return;
    m_EventPlaybackId = event.PlaybackId;
    const std::string resource(CharacterEvent::Resource(event.Name));
    if (kind == CharacterEvent::Kind::Sound)
    {
        const auto sounds = SoundManager::GetInstance();
        if (!sounds) return;
        const bool isLooping = sounds->IsLooping(resource);
        const auto playback = ResolvePlayback(event.Playback, isLooping, SoundPlayback::UntilAnimationEnd);
        // 旧設定で各周に通知が来ても、同じ循環音を重ねない。
        if (isLooping && std::any_of(m_EventSounds.begin(), m_EventSounds.end(),
            [&](const auto& sound) { return sound->IsPlaying(resource); })) return;
        if (playback == SoundPlayback::OneShot)
        {
            sounds->PlayOneShot(resource);
            return;
        }

        auto source = std::make_unique<AudioSource>();
        if (!source->Play(resource)) return;
        std::erase_if(m_EventSounds, [](const auto& active) { return active->IsFinished(); });
        m_EventSounds.push_back(std::move(source));
    }
    else if (kind == CharacterEvent::Kind::Particle)
    {
        const Vector3 rotation = GetWorldRotation();
        ParticleEffect& effect = *m_EventParticles.at(resource);
        effect.Play(GetWorldPosition(), Quaternion::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z));
    }
    else if (kind == CharacterEvent::Kind::Shot)
    {
        if (const auto cameras = CameraManager::GetInstance()) cameras->StartShotByName(resource, this);
    }
    else if (kind == CharacterEvent::Kind::Shake)
    {
        if (const auto cameras = CameraManager::GetInstance()) cameras->RequestShake(HitStrength::Medium);
    }
}

// ===== 毎フレーム =====

void EnemyRobotBase::Update(float deltaTime)
{
    GetMovement().BeginFrame();
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    if (!IsAlive())
    {
        GetMovement().StopLift();
        GetMovement().StopPull();
    }
    UpdateHitReaction(deltaTime);
    m_HitFlashRemaining = std::max(0.0f, m_HitFlashRemaining - deltaTime);
    // 色は被弾時に設定済み。ここでは混合率だけを切り替える。
    m_Appearance.Parameters.Flash.w = (m_HitFlashRemaining > 0.0f) ? 1.0f : 0.0f;
    if (m_EventPlaybackId && m_EventPlaybackId != m_Animation.GetPlaybackId()) StopAnimationEvents();
    m_Animation.Update(deltaTime);
    // 通知中に次の再生へ切り替わるため、今回のイベントだけをコピーして渡す。
    const std::span<const AnimationPlaybackEvent> triggered = m_Animation.GetTriggeredEvents();
    const std::vector<AnimationPlaybackEvent> events(triggered.begin(), triggered.end());
    for (const AnimationPlaybackEvent& event : events)
    {
        if (m_IsCombatEnabled && event.PlaybackId == m_Animation.GetPlaybackId())
        {
            if (event.Kind == AnimationPlaybackEventKind::Marker) PlayAnimationEvent(event);
            else StopAnimationEvents();
        }
        GetActionController().OnAnimationEvent(event);
        // 行動が別の動作へ切り替えていなければ、演出の動作から待機の動作へ戻す。
        if (event.Kind == AnimationPlaybackEventKind::Finished && event.PlaybackId == m_PresentationPlaybackId &&
            event.PlaybackId == m_Animation.GetPlaybackId() && GetActionState() == ActionState::Idle)
        {
            m_Animation.TransitionTo(EnemyRobotAnimationState::Idle);
        }
    }
    if (IsDestroyRequested())
    {
        StopAnimationEvents();
        return;
    }

    // AI 層が次の行動を選んでから、行動層が実行する。攻撃で動かされている間は、行動層が被弾のまま次の行動を断る。
    if (m_IsCombatEnabled)
    {
        m_TargetMemory.Advance(deltaTime);
        UpdateAI(deltaTime);
    }
    GetActionController().Update(CollisionSystem::GetInstance()->CollectStageCollision(), deltaTime);
    UpdateTilt(deltaTime);
    UpdateBodyAndHurtColliders();

    if (m_EventPlaybackId && m_EventPlaybackId != m_Animation.GetPlaybackId()) StopAnimationEvents();
    for (auto& [name, effect] : m_EventParticles)
    {
        if (!effect->IsEmissionEnabled()) continue;
        const Vector3 rotation = GetWorldRotation();
        effect->SetRotation(Quaternion::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z));
        effect->SetPosition(GetWorldPosition());
    }
    const ActionState state = GetActionState();
    const CharacterMovementComponent& movement = GetMovement();
    const Vector3 velocity = movement.GetVelocity();
    const float horizontalSpeedSquared = velocity.x * velocity.x + velocity.z * velocity.z;
    const char* soundName = nullptr;
    if (!m_Traits.IsFlying && IsAlive() && movement.IsGrounded() && horizontalSpeedSquared > 1.0e-6f)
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

bool EnemyRobotBase::IsInArea(const Vector3& position) const
{
    return m_AreaBounds.empty() || std::ranges::any_of(m_AreaBounds, [&position](const BoundingBoxAABB& bounds)
    {
        return position.x >= bounds.Min.x && position.x <= bounds.Max.x &&
            position.y >= bounds.Min.y && position.y <= bounds.Max.y &&
            position.z >= bounds.Min.z && position.z <= bounds.Max.z;
    });
}

Vector3 EnemyRobotBase::FindNearestPointInArea(const Vector3& position) const
{
    Vector3 nearest = position;
    if (const std::optional<Vector3> railPoint = GetMovement().FindRailPathPoint(position))
    {
        nearest.x = railPoint->x;
        nearest.z = railPoint->z;
    }
    return ClampToAreaBounds(nearest);
}

bool EnemyRobotBase::CanWalkToward(const Vector3& destination) const
{
    if (m_AreaBounds.empty()) return true;

    Vector3 step = destination - GetWorldPosition();
    step.y = 0.0f;
    const float distance = step.Length();
    if (distance > m_Body.Radius)
    {
        step *= m_Body.Radius / distance;
    }
    Vector3 footing = GetWorldPosition() + step;
    if (!m_Traits.IsFlying)
    {
        // 上り坂の先でも床より上から探し始めるよう、体の中心の高さから下ろす。
        constexpr float kGroundSearchDistance = 100.0f;
        footing.y = GetBodyCenter().y;
        float hitT = 1.0f;
        if (!CollisionSystem::GetInstance()->RaycastStage({footing, footing - Vector3(0.0f, kGroundSearchDistance, 0.0f)}, hitT)) return false;

        footing.y -= kGroundSearchDistance * hitT;
    }
    return CanStepOnto(footing);
}

bool EnemyRobotBase::CanStepOnto(const Vector3& footing) const
{
    if (m_AreaBounds.empty()) return true;

    const Vector3 position = GetWorldPosition();
    const float distanceSquared = Vector3::DistanceSquared(ClampToAreaBounds(footing), footing);
    if (distanceSquared > 0.0f && distanceSquared >= Vector3::DistanceSquared(ClampToAreaBounds(position), position)) return false;

    // 区域の床より下へは降りない。もう下へ落ちている時は、その高さで動いてよい。
    const float lowest = std::ranges::min(m_AreaBounds, {}, [](const BoundingBoxAABB& bounds) { return bounds.Min.y; }).Min.y;
    return footing.y >= lowest || position.y < lowest;
}

Vector3 EnemyRobotBase::LimitVelocityToArea(const Vector3& velocity, float deltaTime) const
{
    if (m_AreaBounds.empty() || deltaTime <= 0.0f) return velocity;

    const Vector3 position = GetWorldPosition();
    const Vector3 next = position + velocity * deltaTime;
    const Vector3 allowed = ClampToAreaBounds(next);
    if (allowed == next) return velocity;

    // 飛ばされて区域の外にいる間は、近づく動きだけをそのまま通す。
    const Vector3 nearest = ClampToAreaBounds(position);
    if (nearest != position)
    {
        const bool isApproaching = Vector3::DistanceSquared(allowed, next) < Vector3::DistanceSquared(nearest, position);
        return isApproaching ? velocity : Vector3::Zero;
    }
    return (allowed - position) / deltaTime;
}

Vector3 EnemyRobotBase::ClampToAreaBounds(const Vector3& position) const
{
    Vector3 nearest = position;
    float nearestDistanceSquared = std::numeric_limits<float>::max();
    for (const BoundingBoxAABB& bounds : m_AreaBounds)
    {
        const Vector3 point(std::clamp(position.x, bounds.Min.x, bounds.Max.x), position.y,
            std::clamp(position.z, bounds.Min.z, bounds.Max.z));
        const float distanceSquared = Vector3::DistanceSquared(point, position);
        if (distanceSquared < nearestDistanceSquared)
        {
            nearest = point;
            nearestDistanceSquared = distanceSquared;
        }
    }
    return nearest;
}

bool EnemyRobotBase::OnAttackParried()
{
    if (!IsAlive() || m_Parry.RequiredCount <= 0) return false;

    ++m_ParriedCount;
    if (m_ParriedCount < m_Parry.RequiredCount) return false;

    m_ParriedCount = 0;
    m_MoveSound.Stop();
    GetActionController().StartVulnerable(m_Parry.VulnerableSeconds);
    return true;
}

CharacterWeight EnemyRobotBase::GetHitWeight() const
{
    if (GetActionState() == ActionState::Vulnerable) return CharacterWeight::None;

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
    // 被弾動作の出ない攻撃でも、撃った相手に気付く。
    if (isSurvived)
    {
        m_TargetMemory.NoticeByHit(*this);
    }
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

// 撃ちかけの攻撃もここで終わる。既に被弾中か崩れているなら、動作をやり直さない。
void EnemyRobotBase::OnMovedByAttack()
{
    if (IsAlive() && GetActionState() != ActionState::Damaged && GetActionState() != ActionState::Vulnerable)
    {
        GetActionController().OnDamaged();
    }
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
        TiltHurtCapsule(hurt->capsule);
    }
}

void EnemyRobotBase::Explode()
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

void EnemyRobotBase::PlayCounterWarningSound(CounterWarningType type)
{
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot((type == CounterWarningType::JustParry) ? "JustParryWarning" : "JustEvadeWarning");
    }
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
