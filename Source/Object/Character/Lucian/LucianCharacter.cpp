#include "Object/Character/Lucian/LucianCharacter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Camera/Camera.h"

#include "Collision/CollisionSystem.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Graphics/Text/TextRenderer.h"

#include "Input/InputActions.h"

#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"
#include "Object/Character/Lucian/Equipment/LucianSwordTrail.h"
#include "Object/ObjectManager.h"
#include "Object/Projectile/DroneProjectile.h"

#include "Resource/ResourceManager.h"

#include "Scene/Stage/Flow/VictorySettings.h"

namespace
{
    //constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx";
    // 現素材で Dress ウェイトを持つスカート。インポート後の並び順には依存しない。
    constexpr const char* kSkirtMeshName = "Cube.003";
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_UV.png";

    Vector3 GetLockOnPosition(const CharacterBase& targetCharacter)
    {
        for (const Collider& collider : targetCharacter.GetColliders())
        {
            if (collider.IsEnabled && collider.kind == ColliderKind::Hurt)
            {
                return collider.GetCenter();
            }
        }
        const BoundingCapsule& capsule = targetCharacter.GetMovement().GetCapsule();
        return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    }

    // エフェクトを所有するAction・Phaseが、現在の番号から外れたか。Phase番号 0 はAction全体が所有する。
    bool IsEventEffectExpired(std::uint64_t ownerActionSerial, std::uint64_t ownerPhaseSerial, std::uint64_t currentActionSerial, std::uint64_t currentPhaseSerial)
    {
        //return ownerActionSerial != currentActionSerial || (ownerPhaseSerial != 0 && ownerPhaseSerial != currentPhaseSerial);
        // Actionが変わった場合は期限切れ。
        if (ownerActionSerial != currentActionSerial)
        {
            return true;
        }
        // Phaseが指定されている場合、Phaseが変わったら期限切れ。
        if (ownerPhaseSerial != 0 && (ownerPhaseSerial != currentPhaseSerial))
        {
            return true;
        }
        return false;
    }
}

// ===== 初期化・設定・フレーム更新 =====
// 最大体力は Initialize で設定ファイルから設定する。
LucianCharacter::LucianCharacter(ObjectManager& objects, CollisionSystem& collision)
    : PlayableCharacterBase(1), m_Objects(objects), m_Collision(collision), m_ActionController(*this)
{
}

void LucianCharacter::SetSkirtPhysicsEnabled(bool isEnabled)
{
    if (m_IsSkirtPhysicsEnabled == isEnabled) return;

    m_IsSkirtPhysicsEnabled = isEnabled;
    // 再開時は現在の姿勢から始め、停止前の位置と速度を持ち越さない。
    m_SkirtCloth.ResetMotion();
}

bool LucianCharacter::Initialize(std::string& error)
{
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
    m_SkirtSettings = data.Skirt;
    m_LockOnSettings = data.LockOn;
    m_JustEvadeSettings = data.JustEvade;
    ResetMaxHealth(data.MaxHealth);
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
    m_HeadNodeIndex = headNode;
    m_LeftHandNodeIndex = leftHandNode;

    // スカートメッシュを探す。インポート後の並び順には依存しない。
    const std::vector<SkinnedMeshData>& meshes = m_Model->GetMeshes();
    const std::vector<SkinnedMeshData>::const_iterator skirt = std::find_if(meshes.begin(), meshes.end(),
        [](const SkinnedMeshData& mesh) { return mesh.Name == kSkirtMeshName; });
    if (skirt == meshes.end())
    {
        error = "Lucian model is missing the skirt mesh: " + std::string(kSkirtMeshName);
        return false;
    }
    m_SkirtMeshIndex = static_cast<std::size_t>(skirt - meshes.begin());
    if (!m_SkirtCloth.Initialize(*skirt, m_Model->GetSkeleton(), m_SkirtSettings.Cloth, error)) return false;

    // スカートの衝突判定に使う脚のノード番号を探す。インポート後の並び順には依存しない。
    constexpr std::array<const char*, 6> legNodeNames =
    {
        "UpperLeg.L", "LowerLeg.L", "Foot.L", "UpperLeg.R", "LowerLeg.R", "Foot.R"
    };
    for (std::size_t i = 0; i < legNodeNames.size(); ++i)
    {
        m_SkirtLegNodeIndices[i] = m_Model->GetSkeleton().FindNodeIndex(legNodeNames[i]);
        if (m_SkirtLegNodeIndices[i] < 0)
        {
            error = "Lucian skirt collision is missing the leg node: " + std::string(legNodeNames[i]);
            return false;
        }
    }
    if (!m_AnimationController.Initialize(kModelPath, m_Model->GetSkeleton(), m_AnimationDefinitions, m_Playbacks, data.FootIK, error)) return false;

    if (!m_AnimationController.ValidateActionEvents(m_ActionSettings, error)) return false;

    if (!m_Sword.Initialize(m_Model->GetSkeleton(), data.Sword, error) || !m_Drone.Initialize(data.Drone, error)) return false;

    // Actionが使う発射元を準備する。編集時の再構築も同じ処理を使う。
    if (!BuildEventEffectEmitters(m_ActionSettings, m_EventEffectEmitters, error)) return false;
#if defined(_DEBUG)
    m_EditorFootIKSettings = data.FootIK;
#endif
    GetMovement().SetLocalBounds(m_Model->GetLocalBounds());
    const StageCollisionData stageCollision = m_Collision.CollectStageCollision();
    GetMovement().Update(GetTransform(), stageCollision, DirectX::SimpleMath::Vector3::Zero, false, 0.0f);
    Collider body;
    body.type = ColliderType::Capsule;
    body.kind = ColliderKind::Body;
    body.capsule = GetMovement().GetCapsule();
    m_BodyColliderId = AddCollider(std::move(body)).GetId();
    Collider hurt;
    hurt.type = ColliderType::Capsule;
    hurt.kind = ColliderKind::Hurt;
    m_HurtColliderId = AddCollider(std::move(hurt)).GetId();
    Collider just;
    just.type = ColliderType::Sphere;
    just.kind = ColliderKind::Sensor;
    just.IsEnabled = false;
    m_JustEvadeColliderId = AddCollider(std::move(just)).GetId();
    UpdateCombatColliders();
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
    UpdateSkirtCloth(0.0f);
    UpdateWeapons(0.0f);

    // 軌跡は独立したオブジェクトとして世界へ登録する。後続の失敗で孤立させないよう、最後に作る。
    LucianSwordTrailStyleSet trailStyles;
    if (!LucianSwordTrailLoader::Load(trailStyles, error)) return false;

    std::shared_ptr<LucianSwordTrail> swordTrail = std::make_shared<LucianSwordTrail>();
    if (!swordTrail->Initialize(trailStyles, error)) return false;

    m_Objects.Add(swordTrail);
    m_Sword.SetTrail(swordTrail);
    return true;
}

bool LucianCharacter::BuildEventEffectEmitters(const LucianActionSettingsSet& actionSettingsSet,
    EventEffectEmitters& outEmitters, std::string& error)
{
    if (!LucianDataLoader::ValidateEventResources(actionSettingsSet, error)) return false;

    EventEffectEmitters eventEffectEmitters;
    for (const LucianActionSettings& actionSettings : actionSettingsSet.GetAllActionSettings())
    {
        std::map<std::string, std::size_t> countsInAction;
        for (const LucianActionEventDefinition& event : actionSettings.Events)
        {
            if (!event.Name.starts_with("Effect:"))
            {
                continue;
            }
            const std::string name = event.Name.substr(7);
            std::vector<std::unique_ptr<ParticleEmitter>>& emitters = eventEffectEmitters[name];
            if (++countsInAction[name] <= emitters.size())
            {
                continue;
            }
            ParticleEffectData effect;
            std::unique_ptr<ParticleEmitter> emitter = std::make_unique<ParticleEmitter>(ParticleManager::GetInstance());
            if (!ParticleEffectPresets::Load(name, effect, error) || !emitter->Initialize(effect, error))
            {
                error = "Lucian event Effect:" + name + ": " + error;
                return false;
            }
            emitters.push_back(std::move(emitter));
        }
    }
    outEmitters = std::move(eventEffectEmitters);
    return true;
}

void LucianCharacter::SetTransform(const Transform& transform)
{
    m_ActionController.ClearBufferedAction();
    ObjectBase::SetTransform(transform);
    if (!m_Model)
    {
        return;
    }
    // 無効化中の編集でも Body と装備の座標を古いままにしない。
    const StageCollisionData stageCollision = m_Collision.CollectStageCollision();
    GetMovement().Update(
        GetTransform(),
        stageCollision,
        DirectX::SimpleMath::Vector3::Zero,
        false,
        0.0f);
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    // 編集前の IK 結果へ重ねて補正せず、同じ再生時刻の姿勢から作り直す。
    m_AnimationController.Update(0.0f);
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision);
    m_SkirtCloth.ResetMotion();
    UpdateSkirtCloth(0.0f);
    UpdateWeapons(0.0f);
    UpdateSwordCollider();
    UpdateCombatColliders();
}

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
    // ===== 1. 前提の確認 =====
    // 時間が不正なフレームは何もしない（位置を壊さないため）。
    if (!std::isfinite(gameDeltaTime) || gameDeltaTime < 0.0f ||
        !std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;
    // 死亡後は死亡演出だけを進める（演出は未実装）。
    if (!IsAlive())
    {
        UpdateDeathPresentation(gameDeltaTime);
        return;
    }

    // ===== 2. Actionと無関係な計時と、このフレームの準備 =====
    // 「ジャスト回避」の表示の残り時間（実時間）。
    m_JustEvadeMessageRemainingSeconds = std::max(0.0f, m_JustEvadeMessageRemainingSeconds - realDeltaTime);
    // Light の被弾による揺れの残り時間。
    UpdateHitReaction(gameDeltaTime);
    // Area の切替でカメラ基準の方向が変わっても、スティックを大きく変えるまで元の移動方向を保つ。
    UpdateAreaMovementInput(realDeltaTime);
    // 前フレームの判定窓・発生した効果の記録を消す。
    m_Sword.BeginFrame();
    m_ActionController.BeginFrame();
    // 移動と Foot IK が使う地形の当たり判定を集める。
    const StageCollisionData collision = m_Collision.CollectStageCollision();

    // ===== 3. 入力とAction（Actionの処理はすべてここから LucianActionController へ入る） =====
    if (m_AnimationController.IsPreviewing())
    {
        // F3 のAnimationプレビュー中はAnimationだけを再生し、操作は受けない。
        m_AnimationController.Update(realDeltaTime);
    }
    else
    {
        // ボタンの状態を、このフレームのAction入力（方向・押下・押し続け）にまとめる。
        const LucianActionController::Input input = ReadActionInput();
        // 先に「何を始めるか」を決める（回避・跳躍・攻撃・子機を掴むなど）。
        m_ActionController.HandleInput(input, gameDeltaTime, realDeltaTime);
        // Actionを中断しない操作（子機の連射切替・Program・ロックオン・自爆の長押し）。
        UpdateIndependentInput(realDeltaTime);
        // 始めたActionと続いているActionを進める（終了判定・移動・Animationの切替・先行混合）。
        m_ActionController.Update(input, collision, gameDeltaTime);
        // ロックオン中の敵が消えたら解除する。
        UpdateLockOn();
    }

    // ===== 4. Actionの後の見た目（移動と姿勢が確定してから行う） =====
    // イベントが要求した粒子エフェクトを始め、終わったAction・Phaseの循環エフェクトを止める。
    // プレビュー開始でActionを取り消した場合も、循環エフェクトをここで止める。
    UpdateEventEffects();
    // 体の当たり判定を移動後の位置へ合わせる。
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    // 足を地面へ合わせる（斜面・段差）。確定した姿勢と位置を使う。
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), collision);
    // スカートの布の揺れ。足の最終姿勢を使う。
    UpdateSkirtCloth(gameDeltaTime);

    // ===== 5. 装備と当たり判定（剣を先に動かしてから、その位置で判定を作る） =====
    // 剣を手か背中へ付け、子機を追従させる（PodHold 中は左手へ）。
    UpdateWeapons(gameDeltaTime);
    // 剣身に沿った攻撃判定。HitboxOn の間だけ有効。
    UpdateSwordCollider();
    // 被弾判定。回避中はジャスト回避の検出範囲に切り替える。
    UpdateCombatColliders();

    // ===== 6. 子機の射撃（このフレームの子機の位置と照準を使う） =====
    if (IsInputEnabled() && !m_AnimationController.IsPreviewing())
    {
        m_Drone.UpdateShooting(m_Objects, gameDeltaTime);
    }
    else
    {
        // 操作できない間とプレビュー中は連射を止める。
        m_Drone.StopFiring();
    }
}

void LucianCharacter::UpdateSkirtCloth(float deltaTime)
{
    if (!m_IsSkirtPhysicsEnabled) return;

    const Matrix world = GetTransform().GetWorldMatrix();
    const Vector3& scale = GetTransform().GetScale();
    // 非等方拡縮では、最大軸を使って脚の厚みを保守的に覆う。
    const float radiusScale = std::max({std::abs(scale.x), std::abs(scale.y), std::abs(scale.z)});
    std::array<BoundingCapsule, 4> capsules;
    for (std::size_t leg = 0; leg < 2; ++leg)
    {
        const std::size_t first = leg * 3;
        // 関節位置を使う。スキニング用 Offset を含む骨行列からは求めない。
        const Vector3 hip = (m_AnimationController.GetNodeModelMatrix(m_SkirtLegNodeIndices[first]) * world).Translation();
        const Vector3 knee = (m_AnimationController.GetNodeModelMatrix(m_SkirtLegNodeIndices[first + 1]) * world).Translation();
        const Vector3 ankle = (m_AnimationController.GetNodeModelMatrix(m_SkirtLegNodeIndices[first + 2]) * world).Translation();
        capsules[leg * 2] = {hip, knee, (m_SkirtSettings.ThighRadius + m_SkirtSettings.LegMargin) * radiusScale};
        capsules[leg * 2 + 1] = {knee, ankle, (m_SkirtSettings.CalfRadius + m_SkirtSettings.LegMargin) * radiusScale};
    }
    m_SkirtCloth.Update(deltaTime, m_AnimationController.GetBoneMatrices(), world, capsules);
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
        if (m_AnimationController.HasAnimationClip(animationState) && (!currentDefinition || newDefinition.AnimationFile != currentDefinition->AnimationFile))
        {
            return false;
        }
    }
    m_AnimationDefinitions = animationDefinitions;
    m_AnimationController.ApplyPlaybackToAnimators();
    return true;
}
// ===== 操作モード・入力・Action要求 =====

void LucianCharacter::SetMode(Mode mode)
{
    m_Mode = mode;
    m_ActionController.ResetCombatIdleTime();
}

void LucianCharacter::GetActionHints(std::vector<ActionHint>& outHints) const
{
    m_ActionController.GetActionHints(ReadActionInput(), outHints);
}

LucianCharacter::ActionResult LucianCharacter::TryStartAction(ActionState actionState, const DirectX::SimpleMath::Vector3& direction)
{
    return m_ActionController.TryStart(actionState, direction);
}

void LucianCharacter::AttackWithSword()
{
    m_ActionController.RequestLightAttack(GetMoveDirection());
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
    EventEffectEmitters emitters;
    if (!BuildEventEffectEmitters(actionSettingsSet, emitters, error)) return false;

    LucianAnimationController animationController;
    if (!animationController.Initialize(kModelPath, m_Model->GetSkeleton(), animationDefinitions, playbacks, m_EditorFootIKSettings, error)) return false;

    if (!animationController.ValidateActionEvents(actionSettingsSet, error)) return false;

    animationController.SetTransitions(m_AnimationController.GetTransitions());

    // 資源の準備が終わるまで現在のActionには触れない。借用先はローカル変数からメンバーへ戻す。
    m_ActionController.CancelActionAndStopMovement();
    StopEventEffects();
    m_ActionSettings = actionSettingsSet;
    m_AnimationDefinitions = animationDefinitions;
    m_Playbacks = playbacks;
    animationController.RebindDefinitionsAndPlaybacks(m_AnimationDefinitions, m_Playbacks);
    m_AnimationController = std::move(animationController);
    m_EventEffectEmitters = std::move(emitters);
    CharacterMovementComponent::Settings movement = GetMovement().GetSettings();
    movement.JumpVelocity = actionSettingsSet.JumpStart.JumpVelocity;
    GetMovement().SetSettings(movement);
    m_MeleeHitObjectIds.clear();
    UpdateSwordCollider();
    UpdateCombatColliders();
    m_SkirtCloth.ResetMotion();
    UpdateWeapons(0.0f);
    return true;
}
#endif

#if defined(_DEBUG)
bool LucianCharacter::StartAnimationPreview(LucianAnimationState fromAnimation)
{
    if (!IsAlive() || !m_AnimationController.HasAnimationClip(fromAnimation)) return false;

    m_ActionController.CancelActionAndStopMovement();
    return m_AnimationController.StartPreview(fromAnimation);
}
#endif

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

LucianActionController::Input LucianCharacter::ReadActionInput() const
{
    LucianActionController::Input result;
    if (!IsInputEnabled()) return result;

    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return result;

    result.Direction = GetMoveDirection();
    result.IsWalkRequested = input->IsDown(InputAction::Walk);
    result.IsRunRequested = input->IsDown(InputAction::Dash);
    result.IsDashPressed = input->IsPressed(InputAction::Dash);
    result.IsJumpPressed = input->IsPressed(InputAction::Jump);
    result.IsJumpHeld = input->IsDown(InputAction::Jump);
    result.IsLightAttackPressed = input->IsPressed(InputAction::LightAttack);
    result.IsHeavyAttackPressed = input->IsPressed(InputAction::HeavyAttack);
    result.IsLightAttackHeld = input->IsDown(InputAction::LightAttack);
    result.IsHeavyAttackHeld = input->IsDown(InputAction::HeavyAttack);
    return result;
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
        m_Drone.TryFireProgram(m_Objects);
    }
    if (input->IsPressed(InputAction::Interact))
    {
        TryInteract();
    }
    int switchDirection = 0;
    if (GetMovement().GetAreaMovementSettings().Mode == AreaMovementMode::Free3D && GetLockOnTargetPosition())
    {
        switchDirection = input->GetLockTargetSwitchDirection(m_LockOnSettings.SwitchStickDeadZone);
    }
    if (input->IsPressed(InputAction::LockTargetPrevious) || switchDirection < 0)
    {
        TryChangeLockOnTarget(false);
    }
    else if (input->IsPressed(InputAction::LockTargetNext) || switchDirection > 0)
    {
        TryChangeLockOnTarget(true);
    }
    else if (input->IsPressed(InputAction::LockOn))
    {
        TryToggleLockOn();
    }
    UpdateSelfDestructInput(input->IsDown(InputAction::SelfDestruct), input->IsReleased(InputAction::SelfDestruct), deltaTime);
}

void LucianCharacter::UpdateLockOn()
{
    if (m_LockOnTargetId == 0) return;

    if (!GetLockOnTargetPosition())
    {
        m_LockOnTargetId = 0;
        m_ActionController.ClearBufferedAction();
    }
}

bool LucianCharacter::IsLockOnCandidate(const CharacterBase& targetCharacter, float maxDistance) const
{
    const AreaMovementMode mode = GetMovement().GetAreaMovementSettings().Mode;
    return IsAlive() && (mode == AreaMovementMode::Free3D || mode == AreaMovementMode::SideAxis ||
        mode == AreaMovementMode::TopDown2D) && targetCharacter.IsAlive() && !targetCharacter.IsDestroyRequested() && IsEnemyOf(targetCharacter) &&
        Vector3::Distance(GetTransform().GetPosition(), targetCharacter.GetTransform().GetPosition()) <= maxDistance;
}

std::optional<Vector3> LucianCharacter::GetLockOnTargetPosition() const
{
    const CharacterBase* targetCharacter = dynamic_cast<const CharacterBase*>(m_Objects.FindObject(m_LockOnTargetId));
    if (!targetCharacter || !IsLockOnCandidate(*targetCharacter, m_LockOnSettings.ReleaseDistance)) return std::nullopt;

    return GetLockOnPosition(*targetCharacter);
}

std::uint64_t LucianCharacter::SelectLockOnTarget(int switchDirection) const
{
    const Camera* gameplayCamera = GetGameplayCamera();
    if (!gameplayCamera) return 0;

    const Camera& camera = *gameplayCamera;
    Vector3 forward = camera.GetTarget() - camera.GetPosition();
    if (forward.LengthSquared() < 1.0e-6f) return 0;

    forward.Normalize();
    Vector3 right = Vector3::Up.Cross(forward);
    if (right.LengthSquared() < 1.0e-6f) return 0;

    right.Normalize();
    struct Candidate
    {
        std::uint64_t Id;
        float CenterScore;
        float HorizontalAngle;
        float Distance;
    };
    std::vector<Candidate> candidates;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        const CharacterBase* enemy = dynamic_cast<const CharacterBase*>(object.get());
        if (!enemy)
        {
            continue;
        }
        const float maxDistance = (enemy->GetId() == m_LockOnTargetId) ?
            m_LockOnSettings.ReleaseDistance : m_LockOnSettings.AcquireDistance;
        if (!IsLockOnCandidate(*enemy, maxDistance))
        {
            continue;
        }
        Vector3 direction = GetLockOnPosition(*enemy) - camera.GetPosition();
        const float distance = direction.Length();
        if (distance < 1.0e-6f)
        {
            continue;
        }
        direction /= distance;
        const float centerScore = direction.Dot(forward);
        if (centerScore <= 0.0f)
        {
            continue;
        }
        candidates.push_back({enemy->GetId(), centerScore,
            std::atan2(direction.Dot(right), centerScore), distance});
    }
    if (candidates.empty()) return 0;

    if (switchDirection == 0)
    {
        // 画面中央に近い敵を優先し、同じ方向なら近い敵を選ぶ。
        const std::vector<Candidate>::iterator best = std::max_element(candidates.begin(), candidates.end(),
            [](const Candidate& left, const Candidate& rightCandidate)
            {
                if (left.CenterScore != rightCandidate.CenterScore)
                {
                    return left.CenterScore < rightCandidate.CenterScore;
                }
                return left.Distance > rightCandidate.Distance;
            });
        return best->Id;
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& left, const Candidate& rightCandidate)
    {
        if (left.HorizontalAngle != rightCandidate.HorizontalAngle)
        {
            return left.HorizontalAngle < rightCandidate.HorizontalAngle;
        }
        return left.Id < rightCandidate.Id;
    });
    const std::vector<Candidate>::iterator currentCandidate = std::find_if(candidates.begin(), candidates.end(),
        [this](const Candidate& candidate) { return candidate.Id == m_LockOnTargetId; });
    if (currentCandidate == candidates.end())
    {
        return SelectLockOnTarget(0);
    }
    const std::size_t currentIndex = static_cast<std::size_t>(currentCandidate - candidates.begin());
    const std::size_t nextIndex = (switchDirection > 0) ?
        (currentIndex + 1) % candidates.size() : (currentIndex + candidates.size() - 1) % candidates.size();
    return candidates[nextIndex].Id;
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

    if (m_LockOnTargetId != 0)
    {
        m_LockOnTargetId = 0;
        return ActionResult::Started;
    }
    m_LockOnTargetId = SelectLockOnTarget(0);
    return (m_LockOnTargetId != 0) ? ActionResult::Started : ActionResult::Rejected;
}

LucianCharacter::ActionResult LucianCharacter::TryChangeLockOnTarget(bool isNext)
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    if (!GetLockOnTargetPosition()) return ActionResult::Rejected;

    const std::uint64_t targetId = SelectLockOnTarget(isNext ? 1 : -1);
    if (targetId == 0 || targetId == m_LockOnTargetId) return ActionResult::Rejected;

    m_LockOnTargetId = targetId;
    return ActionResult::Started;
}

void LucianCharacter::UpdateSelfDestructInput(bool isHeld, bool isReleased, float deltaTime)
{
    (void)isHeld;
    (void)isReleased;
    (void)deltaTime;
    // 未実装。長押し成立時に TryStartAction(SelfDestruct) を一度だけ要求する。
}

// ===== 装備・当たり判定の同期 =====
// イベントが要求した粒子エフェクトを始め、所有するAction・Phaseが終わった循環エフェクトを止める。
void LucianCharacter::UpdateEventEffects()
{
    using namespace DirectX::SimpleMath;
    const std::uint64_t phaseSerial = m_ActionController.GetPhaseSerial();
    const std::uint64_t actionSerial = m_ActionController.GetActionEventSerial();
    // 所有するAction・Phaseが終わったエフェクトを止めて一覧から外す。
    for (std::vector<ActiveEventEffect>::iterator it = m_ActiveEventEffects.begin(); it != m_ActiveEventEffects.end();)
    {
        if (it->Emitter && !IsEventEffectExpired(it->ActionSerial, it->PhaseSerial, actionSerial, phaseSerial))
        {
            ++it;
            continue;
        }
        if (it->Emitter)
        {
            it->Emitter->Stop();
        }
        it = m_ActiveEventEffects.erase(it);
    }
    const Matrix world = GetTransform().GetWorldMatrix();
    for (const LucianActionController::EffectStart& start : m_ActionController.GetStartedEffects())
    {
        const EventEffectEmitters::iterator found = m_EventEffectEmitters.find(start.EffectName);
        if (found == m_EventEffectEmitters.end())
        {
            continue;
        }
        // 循環中でない発射元を使う。同名のエフェクトを重ねても、位置と発射を取り合わない。
        ParticleEmitter* idleEmitter = nullptr;
        for (const std::unique_ptr<ParticleEmitter>& candidate : found->second)
        {
            const bool isLooping = std::any_of(m_ActiveEventEffects.begin(), m_ActiveEventEffects.end(),
                [&candidate](const ActiveEventEffect& active) { return active.Emitter == candidate.get(); });
            if (candidate && !isLooping)
            {
                idleEmitter = candidate.get();
                break;
            }
        }
        if (!idleEmitter)
        {
            continue;
        }
        ParticleEmitter& emitter = *idleEmitter;
        emitter.Play(Vector3::Transform(start.Offset, world));
        if (!emitter.IsLooping())
        {
            continue;
        }
        // 同じフレームで要求元のPhaseが終わっていれば、開始時の発射だけにする。
        if (IsEventEffectExpired(start.ActionSerial, start.PhaseSerial, actionSerial, phaseSerial))
        {
            emitter.Stop();
        }
        else
        {
            m_ActiveEventEffects.push_back({&emitter, start.Offset, start.ActionSerial, start.PhaseSerial});
        }
    }
    for (const ActiveEventEffect& active : m_ActiveEventEffects)
        if (active.Emitter)
        {
            active.Emitter->SetPosition(Vector3::Transform(active.Offset, world));
        }
}

void LucianCharacter::StopEventEffects()
{
    for (const ActiveEventEffect& active : m_ActiveEventEffects)
        if (active.Emitter)
        {
            active.Emitter->Stop();
        }
    m_ActiveEventEffects.clear();
}

void LucianCharacter::UpdateSwordCollider()
{
    BoundingCapsule capsule;
    if (!m_Sword.TryGetAttackCollider(capsule))
    {
        if (Collider* attack = FindCollider(m_SwordColliderId))
        {
            attack->IsEnabled = false;
        }
        return;
    }
    // 溜め段階で変わる攻撃も含め、現在のActionが与える攻撃を使う。
    const AttackSettings* attackSettings = m_ActionController.GetActiveAttack();
    if (!attackSettings)
    {
        if (Collider* attack = FindCollider(m_SwordColliderId))
        {
            attack->IsEnabled = false;
        }
        return;
    }
    Collider* attack = FindCollider(m_SwordColliderId);
    if (!attack)
    {
        Collider collider;
        collider.type = ColliderType::Capsule;
        collider.kind = ColliderKind::Attack;
        m_SwordColliderId = AddCollider(std::move(collider)).GetId();
        attack = FindCollider(m_SwordColliderId);
    }
    if (!attack) return;

    attack->capsule = capsule;
    attack->Attack = *attackSettings;
    attack->IsEnabled = true;
}

void LucianCharacter::UpdateCombatColliders()
{
    const BoundingCapsule& capsule = GetMovement().GetCapsule();
    const ActionState actionState = m_ActionController.GetActionState();
    const bool isDashing = IsAlive() && !m_AnimationController.IsPreviewing() &&
        (actionState == ActionState::DashForward || actionState == ActionState::DashBackward);
    if (Collider* hurt = FindCollider(m_HurtColliderId))
    {
        hurt->capsule = capsule;
        hurt->IsEnabled = IsAlive() && !m_AnimationController.IsPreviewing() && !isDashing;
    }
    if (Collider* just = FindCollider(m_JustEvadeColliderId))
    {
        just->sphere = {(capsule.StartPoint + capsule.EndPoint) * 0.5f, capsule.Radius * m_JustEvadeSettings.RadiusScale};
        just->IsEnabled = isDashing;
    }
}

void LucianCharacter::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    for (std::size_t index = 0; index < events.size(); ++index)
    {
        const CollisionEvent& event = events[index];
        if (event.OwnColliderId != m_JustEvadeColliderId)
        {
            continue;
        }
        const CharacterBase* attacker = dynamic_cast<const CharacterBase*>(event.Other);
        // 集合外の弾は提出側で敵味方を絞る。通常の接触は敵キャラクターだけを受ける。
        responses[index].IsAccepted = event.OtherCollider.kind == ColliderKind::Attack &&
            (!event.Other || (attacker && IsEnemyOf(*attacker)));
        responses[index].Priority = 1; // Just 通知を通常の命中より先に処理する。
    }
}

void LucianCharacter::OnTriggerEnter(const CollisionEvent& event)
{
    if (event.OwnColliderId != m_JustEvadeColliderId || event.OtherCollider.kind != ColliderKind::Attack) return;

    const std::uint64_t actionId = m_ActionController.GetActionInstanceId();
    // 一回の回避で複数の弾に触れても、成功演出・イベントは一度だけ。
    if (m_LastJustEvadeActionInstanceId == actionId) return;

    m_LastJustEvadeActionInstanceId = actionId;
    m_JustEvadeMessageRemainingSeconds = m_JustEvadeSettings.MessageSeconds;
    m_ActionController.NotifyJustEvade();
}

void LucianCharacter::DrawJustEvadeMessage()
{
    if (m_JustEvadeMessageRemainingSeconds <= 0.0f) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    if (!renderer) return;

    TextRenderer* text = renderer->GetTextRenderer();
    if (!text) return;

    TextStyle style;
    style.Size = m_JustEvadeSettings.MessageFontSize;
    style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
    if (FAILED(text->SetFont(style))) return;

    const float width = static_cast<float>(renderer->GetWidth());
    const float top = static_cast<float>(renderer->GetHeight()) * m_JustEvadeSettings.MessageTopRatio;
    text->DrawStringInBox(L"JUST EVADE", {0.0f, top}, {width, style.Size * 2.0f}, true);
}

void LucianCharacter::OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
{
    if (!IsAlive() || ownCollider.kind != ColliderKind::Attack || otherCollider.kind != ColliderKind::Hurt)
    {
        return;
    }
    if (m_AnimationController.IsPreviewing()) return;

    CharacterBase* character = dynamic_cast<CharacterBase*>(&other);
    if (!character || !character->IsAlive() || !IsEnemyOf(*character)) return;

    // Phaseの切替で素材を再開しても、同じActionの中では同じ相手に一度だけ命中させる。
    const std::uint64_t actionId = m_ActionController.GetActionInstanceId();
    if (m_MeleeActionInstanceId != actionId)
    {
        m_MeleeActionInstanceId = actionId;
        m_MeleeHitObjectIds.clear();
    }
    if (std::find(m_MeleeHitObjectIds.begin(), m_MeleeHitObjectIds.end(), other.GetId()) != m_MeleeHitObjectIds.end())
    {
        return;
    }
    // 壁の向こうへ剣の球が届いても、遮蔽物越しには命中させない。
    Segment trace;
    trace.StartPoint = GetTransform().GetPosition();
    const Vector3 targetCenter = otherCollider.GetCenter();
    trace.StartPoint.y = targetCenter.y;
    trace.EndPoint = targetCenter;
    float hitT = 1.0f;
    if (m_Collision.RaycastStage(trace, hitT) && hitT < 1.0f) return;

    m_MeleeHitObjectIds.push_back(other.GetId());
    // 方向は命中時に確定し、以後の旋回や判定移動には追従しない。
    const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, GetTransform().GetWorldMatrix());
    character->TakeHit(MakeHitInfo(ownCollider, otherCollider, forward));
}

void LucianCharacter::ApplyRenderingSettings(const LucianRenderingSettings& settings)
{
    SetFaceSDFEnabled(settings.IsFaceSDFEnabled);
    m_IsFaceCastShadowEnabled = settings.IsFaceCastShadowEnabled;
    m_FaceShadowSampleOffset = settings.FaceShadowSampleOffset;
    GetAlphaDitherParams() = settings.AlphaDither;
}

LucianRenderingSettings LucianCharacter::GetRenderingSettings() const
{
    LucianRenderingSettings settings;
    settings.IsFaceSDFEnabled = m_IsFaceSDFEnabled;
    settings.IsFaceCastShadowEnabled = m_IsFaceCastShadowEnabled;
    settings.FaceShadowSampleOffset = m_FaceShadowSampleOffset;
    settings.AlphaDither = m_AlphaDitherParams;
    return settings;
}

void LucianCharacter::OnBodyPushed()
{
    // 装備の描画座標だけを同期し、Actionや攻撃イベントを再実行しない。
    UpdateWeapons(0.0f);
    UpdateSwordCollider();
}

void LucianCharacter::UpdateWeapons(float deltaTime)
{
    const Transform& transform = GetTransform();
    // 回転攻撃の間も子機は回転につられず、回転の外側の向きを基準に付いてくる。
    const float followYaw = m_ActionController.GetFollowYaw();
    const AreaMovementSettings& movement = GetMovement().GetAreaMovementSettings();
    const bool is2D = movement.Mode == AreaMovementMode::SideAxis || movement.Mode == AreaMovementMode::TopDown2D;
    const Camera* camera = GetGameplayCamera();
    std::optional<Vector3> aimPosition = GetLockOnTargetPosition();
    std::optional<Segment> aimRay;
    Vector3 orbitDirection = Vector3::Zero;
    Vector3 planeNormal = Vector3::Up;
    if (is2D)
    {
        Vector3 screenRight = Vector3::UnitX;
        if (camera)
        {
            const Vector3 view = camera->GetTarget() - camera->GetPosition();
            const Vector3 right = Vector3::Up.Cross(view);
            if (right.LengthSquared() > 1.0e-6f)
            {
                screenRight = right;
                screenRight.Normalize();
            }
        }
        Vector3 planeRight = screenRight;
        Vector3 planeUp = screenRight.Cross(Vector3::Up);
        if (movement.Mode == AreaMovementMode::SideAxis)
        {
            planeRight = movement.MoveAxis;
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
        planeNormal = planeRight.Cross(planeUp);
        const Vector3 center = m_Drone.GetOrbitCenter2D(transform.GetPosition());
        orbitDirection = Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(followYaw));
        orbitDirection -= planeNormal * orbitDirection.Dot(planeNormal);
        if (orbitDirection.LengthSquared() <= 1.0e-6f)
        {
            orbitDirection = planeRight;
        }
        const std::shared_ptr<InputActions> input = InputActions::GetInstance();
        if (aimPosition)
        {
            const Vector3 toEnemy = *aimPosition - center;
            const Vector3 inPlane = toEnemy - planeNormal * toEnemy.Dot(planeNormal);
            if (inPlane.LengthSquared() > 1.0e-6f)
            {
                orbitDirection = inPlane;
            }
        }
        else if (input && IsInputEnabled() && !m_AnimationController.IsPreviewing())
        {
            const Vector3 aimInput = input->GetValue(InputAction::PodAim);
            if (aimInput.LengthSquared() > 1.0e-6f)
            {
                orbitDirection = planeRight * aimInput.x + planeUp * aimInput.y;
            }
        }
        orbitDirection.Normalize();
        // 非ロック時は主役の前方、またはスティック方向へ主役側から照準線を伸ばす。
        if (!aimPosition)
        {
            aimRay = Segment{center, center + orbitDirection * m_Drone.GetAimRayDistance()};
        }
    }
    else if (!aimPosition && camera)
    {
        Vector3 direction = camera->GetTarget() - camera->GetPosition();
        if (direction.LengthSquared() > 1.0e-6f)
        {
            direction.Normalize();
            aimRay = Segment{camera->GetPosition(), camera->GetPosition() + direction * m_Drone.GetAimRayDistance()};
        }
    }
    if (aimRay)
    {
        float stageT = 1.0f;
        m_Collision.RaycastStage(*aimRay, stageT);
        float enemyT = 1.0f;
        DroneProjectile::FindEnemyOnSegment(m_Objects, *aimRay, 0.0f, enemyT);
        aimPosition = Vector3::Lerp(aimRay->StartPoint, aimRay->EndPoint, std::min(stageT, enemyT));
    }
    if (m_ActionController.GetActionState() == ActionState::PodHold && m_LeftHandNodeIndex >= 0)
    {
        // 子機を掴むActionの間は、左手の現在位置へ飛び、届いたら手に付く。
        const Matrix handWorld = m_AnimationController.GetNodeModelMatrix(m_LeftHandNodeIndex) * transform.GetWorldMatrix();
        m_Drone.UpdateGrab(handWorld.Translation(), transform.GetRotation().y, deltaTime, aimPosition ? &*aimPosition : nullptr);
    }
    else if (is2D && aimPosition)
    {
        m_Drone.Update2D(transform.GetPosition(), orbitDirection, planeNormal, deltaTime, *aimPosition);
    }
    else
    {
        m_Drone.Update(transform.GetPosition(), followYaw, deltaTime,
            aimPosition ? &*aimPosition : nullptr);
    }
    // Animator の現在姿勢を渡す。武器側はキャラクターや入力を読み取らない。
    m_Sword.Update(
        transform.GetWorldMatrix(),
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetGripNodeIndex()),
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetBackNodeIndex()),
        IsCombatModeActive(),
        deltaTime);
}

// ===== 顔 SDF の設定とキャラクター描画 =====
void LucianCharacter::BindFaceSDF()
{
    if (!m_FaceSDFTexture) return;

    using namespace DirectX::SimpleMath;
    // V1 と同じ Head の現在姿勢から、モデルの -Z 前方・+X 右・+Y 上を求める。
    const Matrix headWorld = m_AnimationController.GetNodeModelMatrix(m_HeadNodeIndex) * GetHitModelWorld();
    Vector3 forward = Vector3::TransformNormal({0.0f, 0.0f, -1.0f}, headWorld);
    Vector3 right = Vector3::TransformNormal(Vector3::UnitX, headWorld);
    Vector3 up = Vector3::TransformNormal(Vector3::Up, headWorld);
    forward.Normalize();
    right.Normalize();
    up.Normalize();
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetFaceSDF(forward, right, up, true,
            headWorld.Translation(), m_IsFaceCastShadowEnabled, m_FaceShadowSampleOffset);
    }
    m_FaceSDFTexture->SetGpu(ShaderSlots::FaceSDFTexture);
}

void LucianCharacter::Draw()
{
    if (!IsAlive() || !m_Model || !m_Shader) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    // V1 と同じく、髪や服の両面を描画する。後続オブジェクトには既定の Cull を戻す。
    renderer->SetCullMode(D3D11_CULL_NONE);
    m_Shader->SetGpu();
    renderer->BindToonForDraw();
    renderer->BindAlphaDither(m_AlphaDitherParams);
    if (m_IsFaceSDFEnabled)
    {
        BindFaceSDF();
    }
    m_SkinningPalette.Bind(m_AnimationController.GetBoneMatrices());
    const MeshRenderer* skirtMesh = (m_IsSkirtPhysicsEnabled) ? m_SkirtCloth.GetRenderMesh() : nullptr;
    m_Model->Draw(GetHitModelWorld(), m_Appearance, {m_SkirtMeshIndex, skirtMesh});
    renderer->SetCullMode(D3D11_CULL_BACK);
    // 次の装備・オブジェクトへ、顔 SDF や頭の姿勢を残さない。
    renderer->BindToonForDraw();
    m_Sword.Draw(m_AlphaDitherParams);
    m_Drone.Draw();
    DrawJustEvadeMessage();
}

// ===== ドローン攻撃・ダメージ・死亡処理 =====
void LucianCharacter::FireDrone()
{
    if (IsAlive() && IsInputEnabled() && !m_AnimationController.IsPreviewing())
    {
        m_Drone.Fire(m_Objects);
    }
}

// ノックバックは被弾Actionとして扱い、Actionと先行入力を強制的に中断する。
// 揺れだけの軽攻撃では、Actionも先行入力も維持する。
void LucianCharacter::ApplyHitReaction(const HitInfo& hit, bool isSurvived)
{
    PlayableCharacterBase::ApplyHitReaction(hit, isSurvived);
    const bool isKnockback = hit.Attack.Strength == HitStrength::Medium || hit.Attack.Strength == HitStrength::Heavy;
    if (isKnockback && GetMovement().IsKnockbackActive())
    {
        m_ActionController.OnKnockback();
    }
}

void LucianCharacter::OnDeath()
{
    SetInputEnabled(false);
    m_ActionController.OnDeath();
    UpdateCombatColliders();
    m_JustEvadeMessageRemainingSeconds = 0.0f;
    StopEventEffects();
    m_LockOnTargetId = 0;
    m_Drone.StopFiring();
    if (Collider* attack = FindCollider(m_SwordColliderId))
    {
        attack->IsEnabled = false;
    }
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
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetCullMode(D3D11_CULL_NONE);
    }
    m_Shader->SetVertexGpu();
    m_SkinningPalette.Bind(m_AnimationController.GetBoneMatrices());
    const MeshRenderer* skirtMesh = (m_IsSkirtPhysicsEnabled) ? m_SkirtCloth.GetRenderMesh() : nullptr;
    m_Model->DrawGeometry(GetHitModelWorld(), {m_SkirtMeshIndex, skirtMesh});
    m_Sword.DrawShadow();
    m_Drone.DrawShadow();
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
    }
    for (const LucianActionSettings& actionSettings : data.ActionSettings.GetAllActionSettings())
    {
        for (const LucianActionEventDefinition& event : actionSettings.Events)
            if (event.Name.starts_with("Effect:") && !ParticleEffectPresets::Preload(event.Name.substr(7), cancelled, error)) return false;
    }
    return LucianSword::PreloadResources(cancelled, error) && LucianSwordTrail::PreloadResources(cancelled, error) &&
        LucianDrone::PreloadResources(cancelled, error);
}

bool LucianCharacter::CanBeginVictory(const VictorySettings& settings) const
{
    return m_AnimationController.IsVictoryAnimationAvailable(settings.Animation);
}

bool LucianCharacter::BeginVictory(const VictorySettings& settings)
{
    if (!IsAlive() || !m_AnimationController.PlayVictory(settings.Animation, settings.AnimationBlendSeconds, settings.AnimationSpeed)) return false;

    m_ActionController.CancelActionAndStopMovement();
    StopEventEffects();
    m_Drone.StopFiring();
    m_LockOnTargetId = 0;
    m_JustEvadeMessageRemainingSeconds = 0.0f;
    m_MeleeHitObjectIds.clear();
    SetInputEnabled(false);
    SetGameplayCamera(nullptr);
    UpdateSwordCollider();
    return true;
}

void LucianCharacter::UpdateVictory(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f || !IsAlive()) return;

    const StageCollisionData stage = m_Collision.CollectStageCollision();
    // 空中で触れても地形には着地させる。戦闘入力・攻撃イベント・射撃は更新しない。
    GetMovement().Update(GetTransform(), stage, Vector3::Zero, false, deltaTime);
    m_AnimationController.Update(deltaTime);
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stage);
    UpdateSkirtCloth(deltaTime);
    UpdateWeapons(deltaTime);
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    UpdateSwordCollider();
    UpdateCombatColliders();
}
