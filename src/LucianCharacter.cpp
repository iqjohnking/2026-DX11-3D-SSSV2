#include "LucianCharacter.h"

#include "ResourceManager.h"
#include "Renderer.h"
#include "ShaderSlots.h"
#include "InputActions.h"
#include "CollisionSystem.h"
#include "ObjectManager.h"
#include <algorithm>
#include <cmath>

namespace
{
    //constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx";
    constexpr const char* kAreaMaskPath = "assets/model/DrHeart_Lucian_SF/TEX_Body--mask_1face0body.png";
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_UV.png";

}

// ===== 初期化・設定・フレーム更新 =====
LucianCharacter::LucianCharacter(int maxHealth, ObjectManager& objects, CollisionSystem& collision)
    : PlayableCharacterBase(maxHealth), m_Objects(objects), m_Collision(collision), m_ActionController(*this)
{
    m_Appearance.Outline.Enabled = true;
    // 重力は Movement の設定を維持し、ジャンプ初速だけを動作設定から渡す。
    CharacterMovementComponent::Settings movementSettings = GetMovement().GetSettings();
    movementSettings.JumpVelocity = m_ActionSettings.JumpStart.JumpVelocity;
    GetMovement().SetSettings(movementSettings);
}

bool LucianCharacter::Initialize(std::string& error)
{
    if (!SetActionSettings(m_ActionSettings) || !SetAnimations(m_Animations))
    {
        error = "Lucian action settings are invalid.";
        return false;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    std::shared_ptr<const SkinnedModel> model = resources->LoadSkinnedModel(kModelPath, error);
    if (!model) return false;
    std::shared_ptr<const Shader> shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!shader || !m_SkinningPalette.Initialize(error)) return false;
    std::shared_ptr<const Texture> areaMask = resources->LoadTexture(kAreaMaskPath, error, TextureSamplingMode::Raw);
    if (!areaMask) return false;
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
    m_AreaMaskTexture = std::move(areaMask);
    m_FaceSDFTexture = std::move(faceSDF);
    m_HeadNodeIndex = headNode;
    if (!m_Animation.Initialize(kModelPath, m_Model->GetSkeleton(), m_Animations, error)) return false;
    if (!m_Sword.Initialize(m_Model->GetSkeleton(), error) || !m_Drone.Initialize(error)) return false;
    GetMovement().SetLocalBounds(m_Model->GetLocalBounds());
    const StageCollisionData stageCollision = m_Collision.CollectStageCollision();
    GetMovement().Update(GetTransform(), stageCollision, DirectX::SimpleMath::Vector3::Zero, false, 0.0f);
    Collider body;
    body.type = ColliderType::Capsule;
    body.kind = ColliderKind::Body;
    body.capsule = GetMovement().GetCapsule();
    m_BodyColliderId = AddCollider(std::move(body)).GetId();
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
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
    const StageCollisionData collision = m_Collision.CollectStageCollision();
    if (m_Animation.IsPreviewing())
    {
        m_Animation.BeginFrame();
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
    if (Collider* body = FindCollider(m_BodyColliderId)) body->capsule = GetMovement().GetCapsule();
    m_Animation.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), collision);
    UpdateAnimationEvents();
    UpdateWeapons(deltaTime);
    UpdateSwordCollider();
    m_Drone.UpdateShooting(m_Objects, deltaTime);
}

bool LucianCharacter::SetActionSettings(const LucianActionSettingsSet& actions)
{
    const auto isValidValue = [](float value) { return std::isfinite(value) && value >= 0.0f; };
    if (!std::isfinite(actions.DoubleJump.JumpVelocity) || actions.DoubleJump.JumpVelocity <= 0.0f) return false;
    const LucianActionSettings* settings[] =
    {
        &actions.Idle, &actions.CombatIdle, &actions.Walk, &actions.Jog, &actions.Run,
        &actions.RunTurn180, &actions.DashForward, &actions.DashBackward,
        &actions.AttackA, &actions.AttackARecovery, &actions.AttackB, &actions.AttackBRecovery,
        &actions.AttackC, &actions.JumpStart, &actions.AirIdle, &actions.Land, &actions.DoubleJump,
        &actions.HeavyAttackCharge, &actions.HeavyAttack, &actions.PodGrab, &actions.PodHold,
        &actions.PodRelease, &actions.SelfDestruct, &actions.Dead,
    };
    for (const LucianActionSettings* entry : settings)
    {
        const LucianActionSettings& action = *entry;
        if (!std::isfinite(action.AttackHitboxCenter.x) || !std::isfinite(action.AttackHitboxCenter.y) ||
            !std::isfinite(action.AttackHitboxCenter.z) || !isValidValue(action.AttackHitboxRadius) ||
            action.AttackHitboxRadius <= 0.0f || !action.Attack.IsValid() || !isValidValue(action.StartSpeed) ||
            !isValidValue(action.MaxSpeed) || action.StartSpeed > action.MaxSpeed ||
            !isValidValue(action.Acceleration) || !isValidValue(action.Deceleration) ||
            !isValidValue(action.TurnDegreesPerSecond) || !isValidValue(action.MinimumTurnSpeedScale) ||
            action.MinimumTurnSpeedScale > 1.0f || !isValidValue(action.DurationSeconds) ||
            !isValidValue(action.AccelerationSeconds) || !isValidValue(action.DecelerationSeconds) ||
            !isValidValue(action.ForwardDistance) || !std::isfinite(action.MoveStartNormalizedTime) ||
            !std::isfinite(action.MoveEndNormalizedTime) || action.MoveStartNormalizedTime < 0.0f ||
            action.MoveStartNormalizedTime >= action.MoveEndNormalizedTime || action.MoveEndNormalizedTime > 1.0f ||
            !isValidValue(action.TimeoutSeconds) || !isValidValue(action.DirectionMemorySeconds) ||
            !std::isfinite(action.DirectionDot) || action.DirectionDot < -1.0f || action.DirectionDot > 1.0f ||
            !isValidValue(action.TurnSeconds) || !isValidValue(action.ComboInputLeadSeconds) ||
            !std::isfinite(action.ComboGate) || action.ComboGate < 0.0f || action.ComboGate > 1.0f ||
            !isValidValue(action.MoveCancelTailSeconds) ||
            action.MoveCancelTailSeconds > action.DurationSeconds || !isValidValue(action.JumpVelocity) || !isValidValue(action.InputBufferSeconds))
            return false;
        if ((entry == &actions.DashForward || entry == &actions.DashBackward) &&
            (action.DurationSeconds <= 0.0f || action.AccelerationSeconds + action.DecelerationSeconds > action.DurationSeconds))
            return false;
    }
    m_ActionSettings = actions;
    // 重力は Movement の設定を維持し、ジャンプ初速だけを動作設定から渡す。
    CharacterMovementComponent::Settings movementSettings = GetMovement().GetSettings();
    movementSettings.JumpVelocity = m_ActionSettings.JumpStart.JumpVelocity;
    GetMovement().SetSettings(movementSettings);
    return true;
}

bool LucianCharacter::SetAnimations(const LucianAnimations& animations)
{
    for (std::size_t index = 0; index < LucianAnimationController::kStateCount; ++index)
    {
        const auto state = static_cast<LucianAnimationState>(index);
        const LucianAnimationSettings& settings = *animations.Find(state);
        if (settings.AnimationFile.empty() || !std::isfinite(settings.PlaybackSpeed) || settings.PlaybackSpeed <= 0.0f ||
            !std::isfinite(settings.BlendSeconds) || settings.BlendSeconds < 0.0f ||
            !std::isfinite(settings.FootIKSearchDown) || settings.FootIKSearchDown < 0.0f ||
            !std::isfinite(settings.FootIKContactRange) || settings.FootIKContactRange < 0.0f ||
            !std::isfinite(settings.ModelYawOffsetDegrees)) return false;
        for (const AnimationEventMarker& event : settings.Events)
            if (!std::isfinite(event.NormalizedTime) || event.NormalizedTime < 0.0 ||
                event.NormalizedTime > 1.0 || event.Name.empty()) return false;
        if (m_Animation.HasState(state) && settings.AnimationFile != m_Animations.Find(state)->AnimationFile)
            return false;
    }
    m_Animations = animations;
    m_Animation.RefreshPlaybackSettings();
    return true;
}
// ===== 操作モード・入力・動作要求 =====

void LucianCharacter::SetMode(Mode mode)
{
    m_Mode = mode;
    m_ActionController.ResetCombatIdleTime();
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
    result.Direction = GetMoveDirection();
    result.Walk = input->IsDown(InputAction::Walk);
    result.Run = input->IsDown(InputAction::Dash);
    result.DashPressed = input->IsPressed(InputAction::Dash);
    result.JumpPressed = input->IsPressed(InputAction::Jump);
    result.JumpHeld = input->IsDown(InputAction::Jump);
    result.AttackPressed = input->IsPressed(InputAction::LightAttack);
    result.HeavyAttackPressed = input->IsPressed(InputAction::HeavyAttack);
    result.HeavyAttackReleased = input->IsReleased(InputAction::HeavyAttack);
    result.PodReleasePressed = input->IsPressed(InputAction::PodRelease);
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

// ===== アニメーションイベント・装備・当たり判定の同期 =====
void LucianCharacter::UpdateAnimationEvents()
{
    for (const AnimationPlaybackEvent& event : m_Animation.GetTriggeredEvents())
    {
        m_ActionController.OnAnimationEvent(event);
    }
}

void LucianCharacter::UpdateSwordCollider()
{
    CollisionBoundingSphere sphere;
    if (!m_Sword.TryGetAttackCollider(sphere))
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
    attack->Attack = m_ActionSettings.Find(GetActionState())->Attack;
    attack->Enabled = true;
}

void LucianCharacter::OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
{
    if (!IsAlive() || ownCollider.kind != ColliderKind::Attack || otherCollider.kind != ColliderKind::Hurt)
        return;
    if (m_Animation.IsPreviewing()) return;
    auto* character = dynamic_cast<CharacterBase*>(&other);
    if (!character || !character->IsAlive() || !IsEnemyOf(*character)) return;
    const AnimationPlaybackId playbackId = m_Animation.GetPlaybackId();
    if (m_MeleePlaybackId != playbackId)
    {
        m_MeleePlaybackId = playbackId;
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
    renderer->BindToonForDraw(m_AreaMaskTexture.get());
    renderer->BindAlphaDither(m_AlphaDitherParams);
    if (m_FaceSDFEnabled)
        BindFaceSDF();
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    m_Model->Draw(GetHitModelWorld(), m_Appearance);
    renderer->SetCullMode(D3D11_CULL_BACK);
    // 次の装備・物件へ、顔のマスクや頭の姿勢を残さない。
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

void LucianCharacter::OnDamaged()
{
    m_ActionController.ClearBufferedInput();
}

void LucianCharacter::OnDeath()
{
    SetInputEnabled(false);
    m_ActionController.OnDeath();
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
    m_Model->DrawGeometry(GetHitModelWorld());
    m_Sword.DrawShadow();
    m_Drone.DrawShadow();
}
