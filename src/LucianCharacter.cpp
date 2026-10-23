#include "LucianCharacter.h"
#include "SkinnedModel.h"
#include "Shader.h"

#include "ResourceManager.h"
#include "Renderer.h"
#include "ShaderSlots.h"
#include "InputActions.h"
#include "CollisionSystem.h"
#include "ObjectManager.h"
#include "LucianDataLoader.h"
#include "ParticleEffectPresets.h"
#include "ParticleManager.h"
#include <algorithm>
#include <cmath>

namespace
{
    //constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx";
    // 現素材で Dress ウェイトを持つスカート。インポート後の並び順には依存しない。
    constexpr const char* kSkirtMeshName = "Cube.003";
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_UV.png";

}

// ===== 初期化・設定・フレーム更新 =====
// 最大体力は Initialize で資料檔から設定する。
LucianCharacter::LucianCharacter(ObjectManager& objects, CollisionSystem& collision)
    : PlayableCharacterBase(1), m_Objects(objects), m_Collision(collision), m_ActionController(*this)
{
}

void LucianCharacter::SetSkirtPhysicsEnabled(bool enabled)
{
    if (m_SkirtPhysicsEnabled == enabled) return;
    m_SkirtPhysicsEnabled = enabled;
    // 再開時は現在の姿勢から始め、停止前の位置と速度を持ち越さない。
    m_SkirtCloth.ResetMotion();
}

bool LucianCharacter::Initialize(std::string& error)
{
    // 調整値は資料檔だけから読む。読めない場合は Lucian を作成しない。
    LucianCharacterData data;
    LucianAnimationDefinitionSet animations;
    if (!LucianDataLoader::LoadCharacter(data, error) || !LucianDataLoader::LoadAnimations(animations, error))
        return false;
    if (!GetMovement().SetSettings(data.Movement) || !SetActionSettings(data.Actions) ||
        !SetAnimationDefinitions(animations))
    {
        error = "Lucian movement, action or animation settings are invalid.";
        return false;
    }
    m_SkirtSettings = data.Skirt;
    ResetMaxHealth(data.MaxHealth);
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    std::shared_ptr<const SkinnedModel> model = resources->LoadSkinnedModel(kModelPath, error);
    if (!model) return false;
    std::shared_ptr<const Shader> shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!shader || !m_SkinningPalette.Initialize(error)) return false;
    std::shared_ptr<const Texture> faceSDF = resources->LoadTexture(kFaceSDFPath, error, TextureSamplingMode::Raw);
    if (!faceSDF) return false;
    const int headNode = model->GetSkeleton().FindNodeIndex("Head");
    if (headNode < 0)
    {
        error = "Lucian skeleton is missing the Head node required for Face SDF.";
        return false;
    }
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_FaceSDFTexture = std::move(faceSDF);
    m_HeadNodeIndex = headNode;
    const std::vector<SkinnedMeshData>& meshes = m_Model->GetMeshes();
    const auto skirt = std::find_if(meshes.begin(), meshes.end(),
        [](const SkinnedMeshData& mesh) { return mesh.Name == kSkirtMeshName; });
    if (skirt == meshes.end())
    {
        error = "Lucian model is missing the skirt mesh: " + std::string(kSkirtMeshName);
        return false;
    }
    m_SkirtMeshIndex = static_cast<std::size_t>(skirt - meshes.begin());
    if (!m_SkirtCloth.Initialize(*skirt, m_Model->GetSkeleton(), m_SkirtSettings.Cloth, error)) return false;
    constexpr std::array<const char*, 6> legNodeNames =
    {
        "UpperLeg.L", "LowerLeg.L", "Foot.L", "UpperLeg.R", "LowerLeg.R", "Foot.R"
    };
    for (std::size_t i = 0; i < legNodeNames.size(); ++i)
    {
        m_SkirtLegNodes[i] = m_Model->GetSkeleton().FindNodeIndex(legNodeNames[i]);
        if (m_SkirtLegNodes[i] < 0)
        {
            error = "Lucian skirt collision is missing the leg node: " + std::string(legNodeNames[i]);
            return false;
        }
    }
    if (!m_Animation.Initialize(kModelPath, m_Model->GetSkeleton(), m_AnimationDefinitions, m_Playbacks, data.FootIK, error)) return false;
    if (!m_Sword.Initialize(m_Model->GetSkeleton(), data.Sword, error) || !m_Drone.Initialize(data.Drone, error)) return false;
    // 動作の段階が使う粒子効果。効果名が particles.json にない場合は Lucian を作成しない。
    std::map<std::string, std::unique_ptr<ParticleEmitter>> phaseEffectEmitters;
    for (const LucianActionSettings* action : m_ActionSettings.GetAllActions())
    {
        for (const LucianActionPhaseSettings& phase : action->Phases)
        {
            for (const LucianPhaseEffectSettings& setting : phase.Effects)
            {
                if (phaseEffectEmitters.contains(setting.Effect)) continue;
                ParticleEffectData effect;
                auto emitter = std::make_unique<ParticleEmitter>(ParticleManager::GetInstance());
                if (!ParticleEffectPresets::Load(setting.Effect, effect, error) || !emitter->Initialize(effect, error))
                {
                    error = "Lucian phase effect \"" + setting.Effect + "\": " + error;
                    return false;
                }
                phaseEffectEmitters.emplace(setting.Effect, std::move(emitter));
            }
        }
    }
    m_ActivePhaseEffects.clear();
    m_PhaseEffectEmitters = std::move(phaseEffectEmitters);
    GetMovement().SetLocalBounds(m_Model->GetLocalBounds());
    const StageCollisionData stageCollision = m_Collision.CollectStageCollision();
    GetMovement().Update(GetTransform(), stageCollision, DirectX::SimpleMath::Vector3::Zero, false, 0.0f);
    Collider body;
    body.type = ColliderType::Capsule;
    body.kind = ColliderKind::Body;
    body.capsule = GetMovement().GetCapsule();
    m_BodyColliderId = AddCollider(std::move(body)).GetId();
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
    UpdateSkirtCloth(0.0f);
    UpdateWeapons(0.0f);
    return true;
}

void LucianCharacter::SetTransform(const Transform& transform)
{
    m_ActionController.ClearBufferedInput();
    ObjectBase::SetTransform(transform);
    if (!m_Model)
        return;
    // 無効化中の編集でも Body と装備の座標を古いままにしない。
    const StageCollisionData stageCollision = m_Collision.CollectStageCollision();
    GetMovement().Update(
        GetTransform(),
        stageCollision,
        DirectX::SimpleMath::Vector3::Zero,
        false,
        0.0f);
    if (Collider* body = FindCollider(m_BodyColliderId))
        body->capsule = GetMovement().GetCapsule();
    // 編集前の IK 結果へ重ねて補正せず、同じ再生時刻の姿勢から作り直す。
    m_Animation.Update(0.0f);
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
    m_SkirtCloth.ResetMotion();
    UpdateSkirtCloth(0.0f);
    UpdateWeapons(0.0f);
    UpdateSwordCollider();
}

void LucianCharacter::Update(float deltaTime)
{
    if (!IsAlive()) { UpdateDeathPresentation(deltaTime); return; }
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;
    UpdateHitReaction(deltaTime);
    UpdateAreaMovementInput(deltaTime);
    m_Sword.BeginFrame();
    m_ActionController.BeginFrame();
    const StageCollisionData collision = m_Collision.CollectStageCollision();
    if (m_Animation.IsPreviewing())
    {
        m_Animation.Update(deltaTime);
    }
    else
    {
        const LucianActionController::Input input = ReadActionInput();
        m_ActionController.HandleInput(input, deltaTime);
        UpdateIndependentInput(deltaTime);
        UpdateLockOn();
        m_ActionController.Update(input, collision, deltaTime);
    }
    // プレビュー開始で動作を取り消した場合も、循環効果をここで止める。
    UpdatePhaseEffects();
    if (Collider* body = FindCollider(m_BodyColliderId)) body->capsule = GetMovement().GetCapsule();
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), collision);
    UpdateSkirtCloth(deltaTime);
    UpdateWeapons(deltaTime);
    UpdateSwordCollider();
    m_Drone.UpdateShooting(m_Objects, deltaTime);
}

void LucianCharacter::UpdateSkirtCloth(float deltaTime)
{
    if (!m_SkirtPhysicsEnabled) return;
    const Matrix world = GetTransform().GetWorldMatrix();
    const Vector3& scale = GetTransform().GetScale();
    // 非等方拡縮では、最大軸を使って脚の厚みを保守的に覆う。
    const float radiusScale = std::max({std::abs(scale.x), std::abs(scale.y), std::abs(scale.z)});
    std::array<BoundingCapsule, 4> capsules;
    for (std::size_t leg = 0; leg < 2; ++leg)
    {
        const std::size_t first = leg * 3;
        // 関節位置を使う。スキニング用 Offset を含む骨行列からは求めない。
        const Vector3 hip = (m_Animation.GetNodeModelMatrix(m_SkirtLegNodes[first]) * world).Translation();
        const Vector3 knee = (m_Animation.GetNodeModelMatrix(m_SkirtLegNodes[first + 1]) * world).Translation();
        const Vector3 ankle = (m_Animation.GetNodeModelMatrix(m_SkirtLegNodes[first + 2]) * world).Translation();
        capsules[leg * 2] = {hip, knee, (m_SkirtSettings.ThighRadius + m_SkirtSettings.LegMargin) * radiusScale};
        capsules[leg * 2 + 1] = {knee, ankle, (m_SkirtSettings.CalfRadius + m_SkirtSettings.LegMargin) * radiusScale};
    }
    m_SkirtCloth.Update(deltaTime, m_Animation.GetBoneMatrices(), world, capsules);
}

bool LucianCharacter::SetActionSettings(const LucianActionSettingsSet& actions)
{
    if (!actions.IsValid() || !actions.IsCompatible(m_AnimationDefinitions)) return false;
    // 動作の再生方法は、素材の性質（ループなど）と矛盾してはいけない。
    for (std::size_t index = 0; index < LucianAnimationController::kStateCount; ++index)
    {
        const auto state = static_cast<LucianAnimationState>(index);
        const LucianPlaybackSettings* playback = actions.FindPlayback(state);
        const LucianAnimationDefinition* animation = m_AnimationDefinitions.Find(state);
        if (!playback || (animation && !animation->IsCompatible(*playback))) return false;
    }
    m_ActionSettings = actions;
    for (std::size_t index = 0; index < LucianAnimationController::kStateCount; ++index)
        m_Playbacks[index] = *m_ActionSettings.FindPlayback(static_cast<LucianAnimationState>(index));
    m_Animation.RefreshPlaybackSettings();
    // 重力は Movement の設定を維持し、ジャンプ初速だけを動作設定から渡す。
    CharacterMovementComponent::Settings movementSettings = GetMovement().GetSettings();
    movementSettings.JumpVelocity = m_ActionSettings.JumpStart.JumpVelocity;
    GetMovement().SetSettings(movementSettings);
    return true;
}

bool LucianCharacter::SetAnimationDefinitions(const LucianAnimationDefinitionSet& animations)
{
    if (!m_ActionSettings.IsCompatible(animations)) return false;
    for (std::size_t index = 0; index < LucianAnimationController::kStateCount; ++index)
    {
        const auto state = static_cast<LucianAnimationState>(index);
        const LucianAnimationDefinition* found = animations.Find(state);
        if (!found) return false;
        const LucianAnimationDefinition& settings = *found;
        if (!settings.IsValid() || !settings.IsCompatible(m_Playbacks[index])) return false;
        const LucianAnimationDefinition* current = m_AnimationDefinitions.Find(state);
        if (m_Animation.HasState(state) && (!current || settings.AnimationFile != current->AnimationFile))
            return false;
    }
    m_AnimationDefinitions = animations;
    m_Animation.RefreshPlaybackSettings();
    return true;
}
// ===== 操作モード・入力・動作要求 =====

void LucianCharacter::SetMode(Mode mode)
{
    m_Mode = mode;
    m_ActionController.ResetCombatIdleTime();
}

void LucianCharacter::GetActionHints(std::vector<ActionHint>& outHints) const
{
    m_ActionController.GetActionHints(ReadActionInput(), outHints);
}

LucianCharacter::ActionResult LucianCharacter::TryStartAction(ActionState action, const DirectX::SimpleMath::Vector3& direction)
{
    return m_ActionController.TryStart(action, direction);
}

void LucianCharacter::AttackWithSword()
{
    m_ActionController.RequestAttack(GetMoveDirection());
}

#if defined(_DEBUG)
bool LucianCharacter::StartAnimationPreview(LucianAnimationState from)
{
    if (!IsAlive() || !m_Animation.HasState(from)) return false;
    m_ActionController.Cancel();
    return m_Animation.StartPreview(from);
}
#endif

#if defined(_DEBUG)
void LucianCharacter::StopAnimationPreview()
{
    if (!IsAlive()) { m_Animation.StopPreview(m_Animation.GetState()); return; }
    m_ActionController.Cancel();
    m_Animation.StopPreview(IsCombatModeActive() ? LucianAnimationState::CombatIdle : LucianAnimationState::Idle);
}
#endif

LucianActionController::Input LucianCharacter::ReadActionInput() const
{
    LucianActionController::Input result;
    if (!IsInputEnabled()) return result;
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return result;
    result.Direction = GetMoveDirection();
    result.Walk = input->IsDown(InputAction::Walk);
    result.Run = input->IsDown(InputAction::Dash);
    result.DashPressed = input->IsPressed(InputAction::Dash);
    result.JumpPressed = input->IsPressed(InputAction::Jump);
    result.AttackPressed = input->IsPressed(InputAction::LightAttack);
    result.HeavyAttackPressed = input->IsPressed(InputAction::HeavyAttack);
    result.HeavyAttackHeld = input->IsDown(InputAction::HeavyAttack);
    return result;
}

// 排他動作と独立した装備操作・対話・ロックオン。
void LucianCharacter::UpdateIndependentInput(float deltaTime)
{
    if (!IsInputEnabled()) { UpdateSelfDestructInput(false, false, deltaTime); return; }
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (input->IsPressed(InputAction::PodFireToggle)) m_Drone.TryToggleContinuousFire();
    if (input->IsPressed(InputAction::PodProgram)) m_Drone.TryFireProgram(m_Objects);
    if (input->IsPressed(InputAction::Interact)) TryInteract();
    if (input->IsPressed(InputAction::LockTargetPrevious)) TryChangeLockOnTarget(false);
    else if (input->IsPressed(InputAction::LockTargetNext)) TryChangeLockOnTarget(true);
    else if (input->IsPressed(InputAction::LockOn)) TryToggleLockOn();
    UpdateSelfDestructInput(input->IsDown(InputAction::SelfDestruct), input->IsReleased(InputAction::SelfDestruct), deltaTime);
}

void LucianCharacter::UpdateLockOn()
{
    if (m_LockOnTargetId == 0) return;
    const ObjectBase* target = m_Objects.FindObject(m_LockOnTargetId);
    if (!target || !target->IsActive())
    {
        m_LockOnTargetId = 0;
        m_ActionController.ClearBufferedInput();
    }
}

// ===== インタラクション・ロックオン・補助入力 =====
LucianCharacter::ActionResult LucianCharacter::TryInteract()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;
    // 未実装。所属シーンから近くの対話・操作対象を探し、その対象へ要求する。
    return ActionResult::NotImplemented;
}

LucianCharacter::ActionResult LucianCharacter::TryToggleLockOn()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;
    // 未実装。対象候補と視界を確認し、選択した物件の Id を保存する。
    return ActionResult::NotImplemented;
}

LucianCharacter::ActionResult LucianCharacter::TryChangeLockOnTarget(bool next)
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;
    (void)next;
    // 未実装。現在の対象から前・次の候補へ切り替える。
    return ActionResult::NotImplemented;
}

void LucianCharacter::UpdateSelfDestructInput(bool held, bool released, float deltaTime)
{
    (void)held;
    (void)released;
    (void)deltaTime;
    // 未実装。長押し成立時に TryStartAction(SelfDestruct) を一度だけ要求する。
}

// ===== 装備・当たり判定の同期 =====
// 段階が要求した粒子効果を始め、要求した段階が終わった循環効果を止める。循環中は Lucian に追従する。
void LucianCharacter::UpdatePhaseEffects()
{
    using namespace DirectX::SimpleMath;
    const std::uint64_t phaseSerial = m_ActionController.GetPhaseSerial();
    for (const ActivePhaseEffect& active : m_ActivePhaseEffects)
        if (active.PhaseSerial != phaseSerial) active.Emitter->Stop();
    std::erase_if(m_ActivePhaseEffects, [phaseSerial](const ActivePhaseEffect& active) { return active.PhaseSerial != phaseSerial; });
    const Matrix world = GetTransform().GetWorldMatrix();
    for (const LucianActionController::EffectStart& start : m_ActionController.GetStartedEffects())
    {
        const auto found = m_PhaseEffectEmitters.find(start.Effect.Effect);
        if (found == m_PhaseEffectEmitters.end() || !found->second) continue;
        ParticleEmitter& emitter = *found->second;
        emitter.Play(Vector3::Transform(start.Effect.Offset, world));
        if (!emitter.IsLooping()) continue;
        // 同じフレームで要求元の段階が終わっていれば、開始時の発射だけにする。
        if (start.PhaseSerial != phaseSerial) emitter.Stop();
        else m_ActivePhaseEffects.push_back({&emitter, start.Effect.Offset, phaseSerial});
    }
    for (const ActivePhaseEffect& active : m_ActivePhaseEffects)
        active.Emitter->SetPosition(Vector3::Transform(active.Offset, world));
}

void LucianCharacter::StopPhaseEffects()
{
    for (const ActivePhaseEffect& active : m_ActivePhaseEffects) active.Emitter->Stop();
    m_ActivePhaseEffects.clear();
}

void LucianCharacter::UpdateSwordCollider()
{
    CollisionBoundingSphere sphere;
    if (!m_Sword.TryGetAttackCollider(sphere))
    {
        if (Collider* attack = FindCollider(m_SwordColliderId)) attack->Enabled = false;
        return;
    }
    // 蓄力段階で変わる攻撃も含め、現在の動作が与える攻撃を使う。
    const AttackSettings* attackSettings = m_ActionController.GetActiveAttack();
    if (!attackSettings)
    {
        if (Collider* attack = FindCollider(m_SwordColliderId)) attack->Enabled = false;
        return;
    }
    Collider* attack = FindCollider(m_SwordColliderId);
    if (!attack)
    {
        Collider collider;
        collider.type = ColliderType::Sphere;
        collider.kind = ColliderKind::Attack;
        m_SwordColliderId = AddCollider(std::move(collider)).GetId();
        attack = FindCollider(m_SwordColliderId);
    }
    attack->sphere = sphere;
    attack->Attack = *attackSettings;
    attack->Enabled = true;
}

void LucianCharacter::OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
{
    if (!IsAlive() || ownCollider.kind != ColliderKind::Attack || otherCollider.kind != ColliderKind::Hurt)
        return;
    if (m_Animation.IsPreviewing()) return;
    auto* character = dynamic_cast<CharacterBase*>(&other);
    if (!character || !character->IsAlive() || !IsEnemyOf(*character)) return;
    // 段階の切替で素材を再開しても、同じ動作の中では同じ相手に一度だけ命中させる。
    const std::uint64_t actionId = m_ActionController.GetActionInstanceId();
    if (m_MeleeActionId != actionId)
    {
        m_MeleeActionId = actionId;
        m_MeleeHitObjects.clear();
    }
    if (std::find(m_MeleeHitObjects.begin(), m_MeleeHitObjects.end(), other.GetId()) != m_MeleeHitObjects.end())
        return;
    // 壁の向こうへ剣の球が届いても、遮蔽物越しには命中させない。
    Segment trace;
    trace.StartPoint = GetTransform().GetPosition();
    const Vector3 targetCenter = otherCollider.GetCenter();
    trace.StartPoint.y = targetCenter.y;
    trace.EndPoint = targetCenter;
    float hitT = 1.0f;
    if (m_Collision.RaycastStage(trace, hitT) && hitT < 1.0f) return;
    m_MeleeHitObjects.push_back(other.GetId());
    // 方向は命中時に確定し、以後の旋回や判定移動には追従しない。
    const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, GetTransform().GetWorldMatrix());
    character->TakeHit(MakeHitInfo(ownCollider, otherCollider, forward));
}

void LucianCharacter::UpdateWeapons(float deltaTime)
{
    const Transform& transform = GetTransform();
    m_Drone.Update(transform.GetPosition(), transform.GetRotation().y, deltaTime);
    // Animator の現在姿勢を渡す。武器側はキャラクターや入力を読み取らない。
    m_Sword.Update(
        transform.GetWorldMatrix(),
        m_Animation.GetNodeModelMatrix(m_Sword.GetGripNodeIndex()),
        m_Animation.GetNodeModelMatrix(m_Sword.GetBackNodeIndex()),
        IsCombatModeActive(),
        deltaTime);
}

// ===== 顔 SDF の設定とキャラクター描画 =====
void LucianCharacter::BindFaceSDF()
{
    if (!m_FaceSDFTexture) return;
    using namespace DirectX::SimpleMath;
    // V1 と同じ Head の現在姿勢から、モデルの -Z 前方・+X 右・+Y 上を求める。
    const Matrix headWorld = m_Animation.GetNodeModelMatrix(m_HeadNodeIndex) * GetHitModelWorld();
    Vector3 forward = Vector3::TransformNormal({0.0f, 0.0f, -1.0f}, headWorld);
    Vector3 right = Vector3::TransformNormal(Vector3::UnitX, headWorld);
    Vector3 up = Vector3::TransformNormal(Vector3::Up, headWorld);
    forward.Normalize();
    right.Normalize();
    up.Normalize();
    Renderer::GetInstance()->SetFaceSDF(forward, right, up, true);
    m_FaceSDFTexture->SetGpu(ShaderSlots::FaceSDFTexture);
}

void LucianCharacter::Draw()
{
    if (!IsAlive() || !m_Model || !m_Shader) return;
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    // V1 と同じく、髪や服の両面を描画する。後続物件には既定の Cull を戻す。
    renderer->SetCullMode(D3D11_CULL_NONE);
    m_Shader->SetGpu();
    renderer->BindToonForDraw();
    renderer->BindAlphaDither(m_AlphaDitherParams);
    if (m_FaceSDFEnabled)
        BindFaceSDF();
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    const MeshRenderer* skirtMesh = (m_SkirtPhysicsEnabled) ? m_SkirtCloth.GetRenderMesh() : nullptr;
    m_Model->Draw(GetHitModelWorld(), m_Appearance, {m_SkirtMeshIndex, skirtMesh});
    renderer->SetCullMode(D3D11_CULL_BACK);
    // 次の装備・物件へ、顔 SDF や頭の姿勢を残さない。
    renderer->BindToonForDraw();
    m_Sword.Draw(m_AlphaDitherParams);
    m_Drone.Draw();
}

// ===== ドローン攻撃・ダメージ・死亡処理 =====
void LucianCharacter::FireDrone()
{
    if (IsAlive())
        m_Drone.Fire(m_Objects);
}

// ノックバックは被弾動作として扱い、動作と先行入力を強制的に中断する。
// 揺れだけの軽攻撃では、動作も先行入力も維持する。
void LucianCharacter::ApplyHitReaction(const HitInfo& hit, bool survived)
{
    PlayableCharacterBase::ApplyHitReaction(hit, survived);
    const bool knockback = hit.Attack.Strength == HitStrength::Medium || hit.Attack.Strength == HitStrength::Heavy;
    if (knockback && GetMovement().IsKnockbackActive()) m_ActionController.OnKnockback();
}

void LucianCharacter::OnDeath()
{
    SetInputEnabled(false);
    m_ActionController.OnDeath();
    StopPhaseEffects();
    m_LockOnTargetId = 0;
    m_Drone.StopFiring();
    if (Collider* attack = FindCollider(m_SwordColliderId)) attack->Enabled = false;
    UpdateDeathPresentation(0.0f);
    // 発射済みの弾はシーンの集合が所有し、Lucian とは独立して更新する。
}

void LucianCharacter::UpdateDeathPresentation(float deltaTime)
{
    (void)deltaTime;
    // 未実装。死亡素材・演出を再生し、終了後に集合へ削除を予約する。
}

// ===== シャドウマップ用のキャラクター描画 =====
void LucianCharacter::DrawShadow()
{
    if (!IsAlive() || !m_Model || !m_Shader) return;
    // V1 と同じく髪・服は両面を投影し、更新済みの骨姿勢をそのまま使う。
    Renderer::GetInstance()->SetCullMode(D3D11_CULL_NONE);
    m_Shader->SetVertexGpu();
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    const MeshRenderer* skirtMesh = (m_SkirtPhysicsEnabled) ? m_SkirtCloth.GetRenderMesh() : nullptr;
    m_Model->DrawGeometry(GetHitModelWorld(), {m_SkirtMeshIndex, skirtMesh});
    m_Sword.DrawShadow();
    m_Drone.DrawShadow();
}
