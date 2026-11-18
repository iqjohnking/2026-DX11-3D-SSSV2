#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Audio/SoundManager.h"

#include "Collision/CollisionSystem.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Particles/ParticleEffectPresets.h"

#include "Math/MathUtil.h"

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/ObjectManager.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 転存 FBX は高さ約 239。
    constexpr float kModelScale = 0.0067f;
    constexpr const char* kRangedModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_ranged.fbx";
    constexpr const char* kMeleeModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_melee_electric.fbx";
}

// ===== 初期化と外部からの編集 =====
EnemyRobotBase::EnemyRobotBase(ObjectManager& objects, CollisionSystem& collision, std::shared_ptr<ParticleManager> particles, bool isMelee)
    : EnemyBase(1), m_IsMelee(isMelee), m_Objects(objects), m_Collision(collision),
      m_DeathParticles(std::move(particles))
{
    Collider body;
    body.type = ColliderType::Cylinder;
    body.kind = ColliderKind::Body;
    m_BodyColliderId = AddCollider(std::move(body)).GetId();
    Collider hurt;
    hurt.type = ColliderType::Cylinder;
    hurt.kind = ColliderKind::Hurt;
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
    ResetMaxHealth(data.MaxHealth);
    GetMovement().SetLocalBounds({{-m_Body.Radius, 0.0f, -m_Body.Radius}, {m_Body.Radius, m_Body.Height, m_Body.Radius}});
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const char* modelPath = m_IsMelee ? kMeleeModelPath : kRangedModelPath;
    m_Model = resources->LoadSkinnedModel(modelPath, error);
    if (!m_Model) return false;

    m_Shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!m_Shader || !m_SkinningPalette.Initialize(error)) return false;

    const Skeleton& skeleton = m_Model->GetSkeleton();
    if (!m_Animation.Initialize(modelPath, skeleton, m_AnimationDefinitions, error)) return false;

    if (!InitializeModelEffects(skeleton, error)) return false;

    ParticleEffectData explosion;
    if (!ParticleEffectPresets::Load("RobotExplosion", explosion, error) ||
        !m_DeathParticles.Initialize(explosion, error)) return false;
    // 初期接地と Collider を同期する。初期化で毎フレームの行動処理は呼ばない。
    GetMovement().Update(GetTransform(), m_Collision.CollectStageCollision(), Vector3::Zero, false, 0.0f);
    UpdateBodyAndHurtColliders();
    return true;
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
        m_MoveSound.Stop();
    }
}

void EnemyRobotBase::SetTransform(const Transform& transform)
{
    ObjectBase::SetTransform(transform);
    UpdateBodyAndHurtColliders();
}

// ===== 毎フレームの更新と描画 =====
void EnemyRobotBase::StartLift(float height, float riseSeconds, float holdSeconds)
{
    EnemyBase::StartLift(height, riseSeconds, holdSeconds);
    if (IsAlive() && GetActionState() != ActionState::Damaged)
    {
        GetActionController().OnDamaged();
    }
}

void EnemyRobotBase::Update(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    const bool isLifted = IsAlive() && GetMovement().IsLiftActive();
    if (!IsAlive())
    {
        GetMovement().StopLift();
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
    }
    if (IsDestroyRequested()) return;

    // AI 層が次の行動を選んでから、行動層が実行する。
    if (isLifted)
    {
        GetMovement().Update(GetTransform(), m_Collision.CollectStageCollision(), Vector3::Zero, false, deltaTime);
    }
    else
    {
        UpdateAI(deltaTime);
        GetActionController().Update(m_Collision.CollectStageCollision(), deltaTime);
    }
    UpdateBodyAndHurtColliders();

    const ActionState state = GetActionState();
    const CharacterMovementComponent& movement = GetMovement();
    const Vector3 velocity = movement.GetVelocity();
    const float horizontalSpeedSquared = velocity.x * velocity.x + velocity.z * velocity.z;
    const char* soundName = nullptr;
    if (IsAlive() && movement.IsGrounded() && horizontalSpeedSquared > 1.0e-6f)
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

void EnemyRobotBase::Draw()
{
    if (!m_Model || !m_Shader) return;

    m_Shader->SetGpu();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->BindToonForDraw();
    renderer->BindObjectAlphaDither(m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    m_Model->Draw(GetModelWorld(), m_Appearance);
}

void EnemyRobotBase::DrawShadow()
{
    if (!m_Model || !m_Shader) return;

    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetCullMode(D3D11_CULL_FRONT);
    }
    m_Shader->SetVertexGpu();
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    m_Model->DrawGeometry(GetModelWorld());
}

// ===== 被弾と死亡の通知 =====
// 致命傷と衝撃なしの攻撃では被弾動作を出さない。閃光はどちらでも出す。
void EnemyRobotBase::ApplyHitReaction(const HitInfo& hit, bool isSurvived)
{
    CharacterBase::ApplyHitReaction(hit, isSurvived);

    m_HitFlashRemaining = m_Body.HitFlashSeconds;
    const Vector3& flashColor = m_Body.HitFlashColor;
    m_Appearance.Parameters.Flash = {flashColor.x, flashColor.y, flashColor.z, 1.0f};

    // 衝撃なしの攻撃（子機の通常弾など）は閃光だけで、行動を中断しない。
    if (!isSurvived || hit.Attack.Strength == HitStrength::None) return;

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
}

// ===== 判定・削除・モデル座標の内部処理 =====
void EnemyRobotBase::UpdateBodyAndHurtColliders()
{
    const Vector3& scale = GetTransform().GetScale();
    BoundingCylinder bounds{};
    bounds.Height = m_Body.Height * std::abs(scale.y);
    bounds.Radius = m_Body.Radius * std::max(std::abs(scale.x), std::abs(scale.z));
    bounds.Center = GetTransform().GetPosition() + Vector3(0.0f, bounds.Height * 0.5f, 0.0f);
    // 寸法は共通でも判定は分け、受傷判定だけを無効にできるようにする。
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->cylinder = bounds;
    }
    if (Collider* hurt = FindCollider(m_HurtColliderId))
    {
        hurt->cylinder = bounds;
    }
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
    m_Objects.Remove(*this);
}

Vector3 EnemyRobotBase::GetBodyCenter() const
{
    const float height = m_Body.Height * std::abs(GetTransform().GetScale().y);
    return GetTransform().GetPosition() + Vector3(0.0f, height * 0.5f, 0.0f);
}

Matrix EnemyRobotBase::GetModelWorld() const
{
    // 転存 FBX は +Z が上。足元を原点に保ち、ワールドの +Y に合わせる。
    return Matrix::CreateScale(kModelScale) * Matrix::CreateRotationX(-DirectX::XM_PIDIV2) *
        GetHitModelWorld();
}

bool EnemyRobotBase::PreloadResources(bool isMelee, const std::atomic_bool& cancelled, std::string& error)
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
    const char* modelPath = isMelee ? kMeleeModelPath : kRangedModelPath;
    if (!resources->LoadSkinnedModel(modelPath, error) || cancelled.load()) return false;
    if (!resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true)) return false;
    for (EnemyRobotAnimationState state : {EnemyRobotAnimationState::Idle, EnemyRobotAnimationState::Walk,
        EnemyRobotAnimationState::WalkBack, EnemyRobotAnimationState::Run, EnemyRobotAnimationState::Shoot,
        EnemyRobotAnimationState::Damage, EnemyRobotAnimationState::Death})
    {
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
    return ParticleEffectPresets::Preload("RobotExplosion", cancelled, error);
}

const StageCollisionData& EnemyRobotBase::GetStageCollision() const
{
    return m_Collision.CollectStageCollision();
}
