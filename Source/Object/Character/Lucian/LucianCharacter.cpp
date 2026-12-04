#include "Object/Character/Lucian/LucianCharacter.h"

#include "Graphics/Model/ModelRenderer.h"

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

#include "Camera/Camera.h"

#include "Collision/Collider.h"
#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/AlphaDitherResolve.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Graphics/Particles/ParticleManager.h"

#include "Core/Preferences/PlayerPreferences.h"

#include "Input/InputActions.h"

#include "File/JsonData.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"
#include "Object/Character/Lucian/Equipment/LucianAfterimages.h"
#include "Object/Character/Lucian/Equipment/LucianSwordTrail.h"
#include "Object/ObjectManager.h"
#include "Object/Character/EnemyBase.h"
#include "Object/Projectile/BulletManager.h"

#include "Resource/ResourceManager.h"

#include "Scene/Stage/Flow/VictorySettings.h"

namespace
{
    //constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx";
    // 現素材で Dress ウェイトを持つスカート。インポート後の並び順には依存しない。
    constexpr const char* kSkirtMeshName = "Cube.003";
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
                if (!collider.IsEnabled || collider.kind != ColliderKind::Hurt)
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

    // 名前の粒子効果から発射元を作る。失敗時は nullptr と error を返す。
    std::unique_ptr<ParticleEmitter> CreateEffectEmitter(const std::string& effectName, std::string& error)
    {
        ParticleEffectData effect;
        std::unique_ptr<ParticleEmitter> emitter = std::make_unique<ParticleEmitter>(ParticleManager::GetInstance());
        if (!ParticleEffectPresets::Load(effectName, effect, error) || !emitter->Initialize(effect, error)) return nullptr;

        return emitter;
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
    : PlayableCharacterBase(1), m_Objects(objects), m_Collision(collision), m_ActionController(*this), m_LockOn(*this, objects)
{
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
    m_PodHoldSwaySettings = data.PodHoldSway;
    m_LockOn.SetSettings(data.LockOn);
    m_LockFraming = data.LockFraming;
    m_JustEvadeSettings = data.JustEvade;
    m_ShockwaveSettings = data.AirHeavyShockwave;
    m_SwordSlashes.SetSettings(data.SwordSlashes);
    m_DeathSettings = data.Death;
    m_DeathEmitter = CreateEffectEmitter(m_DeathSettings.Effect, error);
    if (!m_DeathEmitter) return false;

    m_SwordHitEmitter.reset();
    if (!data.Sword.HitEffect.empty())
    {
        m_SwordHitEmitter = CreateEffectEmitter(data.Sword.HitEffect, error);
        if (!m_SwordHitEmitter) return false;
    }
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

    constexpr std::array<std::array<const char*, 2>, 8> kSkirtBoneNames =
    {{
        {"DressA1.L", "DressA3.L"}, {"DressB1.L", "DressB3.L"}, {"DressC1.L", "DressC3.L"}, {"DressD1.L", "DressD3.L"},
        {"DressA1.R", "DressA3.R"}, {"DressB1.R", "DressB3.R"}, {"DressC1.R", "DressC3.R"}, {"DressD1.R", "DressD3.R"},
    }};
    for (std::size_t i = 0; i < kSkirtBoneNames.size(); ++i)
    {
        if (!m_SkirtSprings[i].Initialize(m_Model->GetSkeleton(), kSkirtBoneNames[i], m_SkirtSettings.Spring, error)) return false;
    }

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
    constexpr std::array<std::array<const char*, 2>, 2> kEarBoneNames =
    {{
        {"Ear1.L", "Ear2.L"},
        {"Ear1.R", "Ear2.R"},
    }};
    for (std::size_t i = 0; i < kEarBoneNames.size(); ++i)
    {
        if (!m_EarSprings[i].Initialize(m_Model->GetSkeleton(), kEarBoneNames[i], data.EarSpring, error)) return false;
    }
    if (!m_AnimationController.Initialize(kModelPath, m_Model->GetSkeleton(), m_AnimationDefinitions, m_Playbacks, data.FootIK, error)) return false;

    if (!m_AnimationController.ValidateActionEvents(m_ActionSettings, error))
    {
        error = JsonData::DescribeError(LucianDataLoader::kCharacterPath, error);
        return false;
    }

    if (!m_Sword.Initialize(m_Model->GetSkeleton(), data.Sword, error) || !m_Drone.Initialize(data.Drone, error)) return false;

    // Actionが使う発射元を準備する。編集時の再構築も同じ処理を使う。
    if (!BuildEventEffectEmitters(m_ActionSettings, m_EventEffectEmitters, error)) return false;
#if defined(_DEBUG)
    m_EditorFootIKSettings = data.FootIK;
#endif
    GetMovement().SetLocalBounds(m_Model->GetLocalBounds());
    const StageCollisionData& stageCollision = m_Collision.CollectStageCollision();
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
    Collider area;
    area.type = ColliderType::Cylinder;
    area.kind = ColliderKind::Attack;
    area.IsEnabled = false;
    m_AttackAreaColliderId = AddCollider(std::move(area)).GetId();
    Collider shockwave;
    shockwave.type = ColliderType::Cylinder;
    shockwave.kind = ColliderKind::Attack;
    shockwave.IsEnabled = false;
    m_ShockwaveColliderId = AddCollider(std::move(shockwave)).GetId();
    UpdateCombatColliders();
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision, 0.0f);
    UpdateEarSprings(0.0f);
    UpdateSkirt(0.0f);
    const Matrix headWorld = m_AnimationController.GetNodeModelMatrix(m_HeadNodeIndex) * GetTransform().GetWorldMatrix();
    m_Drone.SetSpawnPositionAboveHead(headWorld.Translation());
    UpdateWeapons(0.0f);

    // 軌跡は独立したオブジェクトとして世界へ登録する。後続の失敗で孤立させないよう、最後に作る。
    LucianSwordTrailStyleSet trailStyles;
    if (!LucianSwordTrailLoader::Load(trailStyles, error)) return false;

    std::shared_ptr<LucianSwordTrail> swordTrail = std::make_shared<LucianSwordTrail>();
    if (!swordTrail->Initialize(trailStyles, error)) return false;

    m_Objects.Add(swordTrail);
    m_Sword.SetTrail(swordTrail);

    // 残像も独立した半透明オブジェクト。本体の寿命と別に走るので、世界へ登録して持たせる。
    std::shared_ptr<LucianAfterimages> afterimages = std::make_shared<LucianAfterimages>();
    if (!afterimages->Initialize(m_Model, data.Afterimage, error)) return false;

    m_Objects.Add(afterimages);
    m_Afterimages = std::move(afterimages);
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
        // 一つのActionの中で同じ名前を使う数だけ発射元を用意する。
        const auto addEmitter = [&](const std::string& name)
        {
            std::vector<std::unique_ptr<ParticleEmitter>>& emitters = eventEffectEmitters[name];
            if (++countsInAction[name] <= emitters.size()) return true;

            ParticleEffectData effect;
            std::unique_ptr<ParticleEmitter> emitter = std::make_unique<ParticleEmitter>(ParticleManager::GetInstance());
            if (!ParticleEffectPresets::Load(name, effect, error) || !emitter->Initialize(effect, error))
            {
                error = "Lucian event Effect:" + name + ": " + error;
                return false;
            }
            emitters.push_back(std::move(emitter));
            return true;
        };
        for (const LucianActionEventDefinition& event : actionSettings.Events)
        {
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Effect &&
                !addEmitter(std::string(GetLucianActionEventResourceName(event.Name)))) return false;
        }
        // 溜めを放した後の詰め寄りの間に出すエフェクトも、イベントと同じ発射元から出す。
        for (const LucianChargeLevelSettings& level : actionSettings.ChargeLevels)
        {
            if (!level.RushEffect.empty() && !addEmitter(level.RushEffect)) return false;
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
    const StageCollisionData& stageCollision = m_Collision.CollectStageCollision();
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
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stageCollision, 0.0f);
    ResetSkirtMotion();
    for (BoneSpringChain& ear : m_EarSprings)
    {
        ear.ResetMotion();
    }
    UpdateEarSprings(0.0f);
    UpdateSkirt(0.0f);
    UpdateWeapons(0.0f);
    UpdateAttackColliders();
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
    // 運鏡はゲーム時間で進める。今回のイベントが始めた運鏡は次のフレームから重みを持つ。死亡中も退出を続ける。
    UpdateCameraShot(gameDeltaTime);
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
    m_AttackWindow.IsPassedThisFrame = m_AttackWindow.IsOpen;
    m_ActionController.BeginFrame();
    // 移動と Foot IK が使う地形の当たり判定を集める。
    const StageCollisionData& collision = m_Collision.CollectStageCollision();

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
        UpdateLockOn();
    }

    // 回避と反撃の無敵が終わった次のフレームから、追加分を実時間で数える。
    if (!isJustEvadingAtFrameStart && !IsJustEvading())
    {
        m_PostEvadeInvincibilityRemainingSeconds = std::max(0.0f, m_PostEvadeInvincibilityRemainingSeconds - realDeltaTime);
    }

    // ===== 4. Actionの後の見た目（移動と姿勢が確定してから行う） =====
    // 体の当たり判定を移動後の位置へ合わせる。
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    // 足を地面へ合わせる（斜面・段差）。確定した姿勢と位置を使う。
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), collision, gameDeltaTime);
    UpdatePodHoldSway(velocityBeforeMovement, gameDeltaTime);
    // 耳の揺れ。頭の最終姿勢と子機を掴んだ傾きを使う。
    UpdateEarSprings(gameDeltaTime);
    // スカートの揺れ。足の最終姿勢を使う。布か骨のばねかは本機の選択値で決まる。
    UpdateSkirt(gameDeltaTime);

    // ===== 5. 装備と当たり判定（剣を先に動かしてから、その位置で判定を作る） =====
    // 剣を手か背中へ付け、子機を追従させる（PodHold 中は左手へ）。
    const bool isPodAimAccepted = actions && IsInputEnabled() && !m_AnimationController.IsPreviewing();
    UpdateWeapons(gameDeltaTime, isPodAimAccepted ? actions->GetValue(InputAction::PodAim) : Vector3::Zero);
    // イベントの粒子エフェクト。剣に貼るものが最新の剣の姿勢に合うよう、剣の更新の後に行う。
    // プレビュー開始でActionを取り消した場合も、循環エフェクトをここで止める。
    if (!m_IsActionPresentationActive)
    {
        UpdateEventEffects(gameDeltaTime);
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
        m_Drone.UpdateShooting(m_Objects, GetFaction(), gameDeltaTime);
    }
}

bool LucianCharacter::IsPodHoldGripActive() const
{
    return m_ActionController.GetActionState() == ActionState::PodHold && m_Drone.IsInHand() && m_LeftHandNodeIndex >= 0;
}

void LucianCharacter::UpdatePodHoldSway(const Vector3& velocityBeforeMovement, float deltaTime)
{
    if (!IsPodHoldGripActive())
    {
        m_PodHoldSwayImpulse = Vector3::Zero;
        m_PodHoldSway = Vector3::Zero;
        return;
    }
    if (deltaTime <= 0.0f || m_PodHoldSwaySettings.RatePerSecond <= 0.0f) return;

    // 水平速度が変わった分だけ、体が元の動きに引かれる。時間とともに傾きは元へ戻る。
    Vector3 velocityLag = velocityBeforeMovement - GetMovement().GetVelocity();
    velocityLag.y = 0.0f;
    m_PodHoldSwayImpulse += velocityLag;
    const float time = m_PodHoldSwaySettings.RatePerSecond * deltaTime;
    const float decay = std::exp(-time);
    const float impulseBlend = (decay > 0.0f) ? time * decay : 0.0f;
    m_PodHoldSway = m_PodHoldSway * decay + m_PodHoldSwayImpulse * impulseBlend;
    m_PodHoldSwayImpulse *= decay;
}

Matrix LucianCharacter::GetPodHoldSwayOffset(const Matrix& world) const
{
    if (!IsPodHoldGripActive()) return Matrix::Identity;

    const Vector3 axis = m_PodHoldSway.Cross(Vector3::Up);
    const float swaySpeed = axis.Length();
    const float degrees = std::min(swaySpeed * m_PodHoldSwaySettings.DegreesPerSpeed, m_PodHoldSwaySettings.MaxDegrees);
    if (swaySpeed <= 1.0e-6f || degrees <= 0.0f) return Matrix::Identity;

    // 左手を支点に表示だけを回し、掴む位置を保つ。
    const Vector3 handPosition = (m_AnimationController.GetNodeModelMatrix(m_LeftHandNodeIndex) * world).Translation();
    const Matrix rotation = Matrix::CreateFromAxisAngle(axis / swaySpeed, DirectX::XMConvertToRadians(degrees));
    return Matrix::CreateTranslation(-handPosition) * rotation * Matrix::CreateTranslation(handPosition);
}

Matrix LucianCharacter::GetPodHoldGripShakeOffset(const Matrix& hitWorld) const
{
    if (!IsPodHoldGripActive()) return Matrix::Identity;

    // 軽い被弾で表示がずれても、子機と左手は一緒に動かす。
    return Matrix::CreateTranslation(hitWorld.Translation() - GetTransform().GetPosition());
}

void LucianCharacter::UpdateSkirt(float deltaTime)
{
    Matrix world = m_ActionController.GetSpinAttackLeanWorld(GetTransform().GetWorldMatrix());
    world *= GetPodHoldSwayOffset(world);
    const Vector3& scale = GetTransform().GetScale();
    // 非等方拡縮では、最大軸を使って脚の厚みを保守的に覆う。
    const float radiusScale = std::max({std::abs(scale.x), std::abs(scale.y), std::abs(scale.z)});
    const float thighRadius = m_IsSkirtBoneSpringEnabled ? m_SkirtSettings.SpringThighRadius : m_SkirtSettings.ThighRadius;
    const float calfRadius = m_IsSkirtBoneSpringEnabled ? m_SkirtSettings.SpringCalfRadius : m_SkirtSettings.CalfRadius;
    const float legMargin = m_IsSkirtBoneSpringEnabled ? m_SkirtSettings.SpringLegMargin : m_SkirtSettings.LegMargin;
    std::array<BoundingCapsule, 4> capsules;
    for (std::size_t leg = 0; leg < 2; ++leg)
    {
        const std::size_t first = leg * 3;
        // 関節位置を使う。スキニング用 Offset を含む骨行列からは求めない。
        const Vector3 hip = (m_AnimationController.GetNodeModelMatrix(m_SkirtLegNodeIndices[first]) * world).Translation();
        const Vector3 knee = (m_AnimationController.GetNodeModelMatrix(m_SkirtLegNodeIndices[first + 1]) * world).Translation();
        const Vector3 ankle = (m_AnimationController.GetNodeModelMatrix(m_SkirtLegNodeIndices[first + 2]) * world).Translation();
        capsules[leg * 2] = {hip, knee, (thighRadius + legMargin) * radiusScale};
        capsules[leg * 2 + 1] = {knee, ankle, (calfRadius + legMargin) * radiusScale};
    }
    if (!m_IsSkirtBoneSpringEnabled)
    {
        m_SkirtCloth.Update(deltaTime, m_AnimationController.GetBoneMatrices(), world, capsules);
        return;
    }
    m_AnimationController.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& localPose)
    {
        for (BoneSpringChain& strip : m_SkirtSprings)
        {
            strip.Apply(skeleton, localPose, world, deltaTime, capsules);
        }
    });
}

void LucianCharacter::ResetSkirtMotion()
{
    // 布の姿勢が無効になると、布を更新しない間は元のメッシュが描かれる。
    m_SkirtCloth.ResetMotion();
    for (BoneSpringChain& strip : m_SkirtSprings)
    {
        strip.ResetMotion();
    }
}

void LucianCharacter::ApplyPlayerPreferences(const PlayerPreferencesData& preferences)
{
    // タイトル演出は骨の揺れに固定し、通常ゲームの本機設定は書き換えない。
    const bool isBoneSpring = m_IsActionPresentationActive || preferences.SkirtMotion == PlayerPreferencesData::kSkirtMotionBoneSpring;
    if (isBoneSpring == m_IsSkirtBoneSpringEnabled) return;

    m_IsSkirtBoneSpringEnabled = isBoneSpring;
    ResetSkirtMotion();
}

void LucianCharacter::UpdateEarSprings(float deltaTime)
{
    Matrix world = m_ActionController.GetSpinAttackLeanWorld(GetTransform().GetWorldMatrix());
    world *= GetPodHoldSwayOffset(world);
    m_AnimationController.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& localPose)
    {
        for (BoneSpringChain& ear : m_EarSprings)
        {
            ear.Apply(skeleton, localPose, world, deltaTime);
        }
    });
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
// ===== 操作モード・入力・Action要求 =====

void LucianCharacter::SetMode(Mode mode)
{
    m_Mode = mode;
    m_ActionController.ResetCombatIdleTime();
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
    UpdateAttackColliders();
    UpdateCombatColliders();
    ResetSkirtMotion();
    for (BoneSpringChain& ear : m_EarSprings)
    {
        ear.ResetMotion();
    }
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

// ===== 移動入力 =====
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
    if (!IsInputEnabled() || !IsAlive()) return Vector3::Zero;

    const CharacterMovementComponent& movement = GetMovement();
    if (m_DirectionHoldRemaining > 0.0f && !movement.GetAreaMovementSettings().RailPathPoints.empty())
    {
        const Vector3 position = GetTransform().GetPosition();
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
        return GetMovement().GetRailPathDirection(GetTransform().GetPosition(), input.x);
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
        m_Drone.TryFireProgram(m_Objects);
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

void LucianCharacter::UpdateLockOn()
{
    const bool hasTargetExpired = m_LockOn.Update(GetGameplayCamera());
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

// ===== 装備・当たり判定の同期 =====
// イベントが要求した粒子エフェクトを始め、所有するAction・Phaseが終わった循環エフェクトを止める。
void LucianCharacter::UpdateEventEffects(float deltaTime)
{
    using namespace DirectX::SimpleMath;
    const std::uint64_t phaseSerial = m_ActionController.GetPhaseSerial();
    const std::uint64_t actionSerial = m_ActionController.GetActionEventSerial();
    // 所有するAction・Phaseが終わったエフェクトを止めて一覧から外す。
    // Phase だけが終わったものは lingerSeconds の間は発射を続ける。Action が変わったとき（中断を含む）は続けない。
    for (std::vector<ActiveEventEffect>::iterator it = m_ActiveEventEffects.begin(); it != m_ActiveEventEffects.end();)
    {
        if (it->Emitter && !IsEventEffectExpired(it->ActionSerial, it->PhaseSerial, actionSerial, phaseSerial))
        {
            ++it;
            continue;
        }
        if (it->Emitter && it->ActionSerial == actionSerial && it->LingerSeconds > 0.0f)
        {
            it->ExpiredSeconds += deltaTime;
            if (it->ExpiredSeconds < it->LingerSeconds)
            {
                ++it;
                continue;
            }
        }
        if (it->Emitter)
        {
            it->Emitter->Stop();
        }
        it = m_ActiveEventEffects.erase(it);
    }
    const Matrix world = GetTransform().GetWorldMatrix();
    // 発射の向きは主役の向き。出現範囲と初速度が主役の前後左右に沿う。
    const Vector3& rotationAngles = GetTransform().GetRotation();
    const Quaternion characterRotation = Quaternion::CreateFromYawPitchRoll(rotationAngles.y, rotationAngles.x, rotationAngles.z);
    // 貼り付け先ごとの発射位置と向き。剣に貼るものは、剣の最新の姿勢に追従する。
    const auto resolvePose = [&](LucianEffectAttach attach, const Vector3& offset, Vector3& outPosition, Quaternion& outRotation)
    {
        if (attach == LucianEffectAttach::Sword)
        {
            m_Sword.GetEffectPose(offset, outPosition, outRotation);
            return;
        }
        outPosition = Vector3::Transform(offset, world);
        outRotation = characterRotation;
    };
    for (const LucianActionController::EffectStart& start : m_ActionController.GetStartedEffects())
    {
        const EventEffectEmitters::iterator found = m_EventEffectEmitters.find(start.EffectName);
        if (found == m_EventEffectEmitters.end())
        {
            continue;
        }
        // 使用中でない発射元を使う。同名のエフェクトを重ねても、位置と発射を取り合わない。
        ParticleEmitter* idleEmitter = nullptr;
        for (const std::unique_ptr<ParticleEmitter>& candidate : found->second)
        {
            const bool isInUse = std::any_of(m_ActiveEventEffects.begin(), m_ActiveEventEffects.end(),
                [&candidate](const ActiveEventEffect& active) { return active.Emitter == candidate.get(); });
            if (candidate && !isInUse)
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
        Vector3 position;
        Quaternion rotation;
        resolvePose(start.Attach, start.Offset, position, rotation);
        emitter.SetRotation(rotation);
        emitter.Play(position);
        // 一回きりのエフェクトも所有者が終わるまで位置を更新し、followSeconds の層の粒子を主役へ追従させる。
        // 同じフレームで要求元のPhaseが終わっていれば、開始時の発射だけにする（lingerSeconds があれば続ける）。
        if (IsEventEffectExpired(start.ActionSerial, start.PhaseSerial, actionSerial, phaseSerial) && start.LingerSeconds <= 0.0f)
        {
            emitter.Stop();
        }
        else
        {
            m_ActiveEventEffects.push_back({&emitter, start.Offset, start.ActionSerial, start.PhaseSerial, start.Attach, start.LingerSeconds, 0.0f});
        }
    }
    for (const ActiveEventEffect& active : m_ActiveEventEffects)
    {
        if (active.Emitter)
        {
            Vector3 position;
            Quaternion rotation;
            resolvePose(active.Attach, active.Offset, position, rotation);
            active.Emitter->SetPosition(position);
            active.Emitter->SetRotation(rotation);
        }
    }
}

void LucianCharacter::StopEventEffects()
{
    for (const ActiveEventEffect& active : m_ActiveEventEffects)
    {
        if (active.Emitter)
        {
            active.Emitter->Stop();
        }
    }
    m_ActiveEventEffects.clear();
}

void LucianCharacter::BeginJustEvadeAttackLaunch()
{
    m_JustEvadeLiftedIds.clear();
    // 捕まえた敵を浮かせるため、このフレームだけ判定を出す。
    m_AttackWindow = {};
    m_AttackWindow.Shape = LucianActionTable::LucianAttackShape::CounterArea;
    m_AttackWindow.AreaMode = AttackAreaMode::Launch;
    m_AttackWindow.IsPassedThisFrame = true;
}

void LucianCharacter::EndJustEvadeAttackLaunch(bool isReleasingEnemies)
{
    CloseAttackColliders();
    if (isReleasingEnemies)
    {
        for (std::uint64_t id : m_JustEvadeLiftedIds)
        {
            if (CharacterBase* target = dynamic_cast<CharacterBase*>(m_Objects.FindObject(id)))
            {
                target->StopLift();
            }
        }
    }
    m_JustEvadeLiftedIds.clear();
}

void LucianCharacter::OpenAttackWindow(const LucianActionSettings& settings)
{
    using LucianActionTable::LucianAttackShape;
    const LucianAttackShape shape = LucianActionTable::GetActionStateEntry(GetActionState()).AttackShape;
    if (shape == LucianAttackShape::None) return;
    // 剣を振る形は剣身の太さで判定と軌跡を作る。太さが不正なら窓を開かない。
    const float radius = settings.AttackHitboxRadius;
    if (LucianActionTable::IsSwordSwung(shape) && (!std::isfinite(radius) || radius <= 0.0f)) return;

    // 範囲攻撃は新しい判定窓で、同じ相手へ再び命中できるようにする。
    if (LucianActionTable::IsAreaShape(shape))
    {
        m_MeleeHitObjectIds.clear();
    }
    m_AttackWindow.Shape = shape;
    m_AttackWindow.AreaMode = AttackAreaMode::Damage;
    m_AttackWindow.SwordRadius = radius;
    m_AttackWindow.Strength = settings.Attack.Strength;
    m_AttackWindow.IsOpen = m_AttackWindow.IsPassedThisFrame = true;
}

void LucianCharacter::CloseAttackColliders()
{
    m_AttackWindow.IsOpen = m_AttackWindow.IsPassedThisFrame = false;
    m_IsShockwavePending = false;
    for (const ColliderId id : {m_SwordColliderId, m_AttackAreaColliderId, m_ShockwaveColliderId})
    {
        if (Collider* collider = FindCollider(id))
        {
            collider->IsEnabled = false;
        }
    }
}

void LucianCharacter::UpdateAttackAreaCollider(const AttackSettings& attack)
{
    Collider* area = FindCollider(m_AttackAreaColliderId);
    if (!area) return;

    if (m_AttackWindow.Shape == LucianActionTable::LucianAttackShape::SpinArea)
    {
        // 回転や傾きに関係なく、体の高さに合わせた円柱で判定する。
        const BoundingCapsule& body = GetMovement().GetCapsule();
        area->cylinder.Center = (body.StartPoint + body.EndPoint) * 0.5f;
        area->cylinder.Radius = m_ActionSettings.SpinAttack.AttackHitboxRadius;
        area->cylinder.Height = std::abs(body.EndPoint.y - body.StartPoint.y) + 2.0f * body.Radius;
    }
    else
    {
        // 反撃の円柱は足元を中心に、上下へ同じ高さだけ広げる。
        const LucianJustEvadeAttackSettings& lift = m_ActionSettings.JustEvadeAttackLift;
        area->cylinder.Center = GetTransform().GetPosition();
        area->cylinder.Radius = lift.Radius;
        area->cylinder.Height = lift.VerticalRange * 2.0f;
    }
    area->Attack = attack;
    area->IsEnabled = true;
}

void LucianCharacter::StartAfterimages()
{
    if (!m_Afterimages) return;

    // 前・後・左・右は、主役がいま向いている水平方向が基準。
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, GetTransform().GetWorldMatrix());
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return;

    forward.Normalize();
    m_Afterimages->Begin(m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld()), forward);
}

void LucianCharacter::UpdateShockwaveCollider()
{
    Collider* shockwave = FindCollider(m_ShockwaveColliderId);
    if (!shockwave) return;

    // 要求された次の更新で一フレームだけ開く。足元の高さが底で、円柱の中心は高さの半分上。
    shockwave->IsEnabled = m_IsShockwavePending;
    if (!m_IsShockwavePending) return;

    m_IsShockwavePending = false;
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, GetTransform().GetWorldMatrix());
    forward.y = 0.0f;
    if (forward.LengthSquared() > 1.0e-6f)
    {
        forward.Normalize();
    }
    shockwave->cylinder.Center = GetTransform().GetPosition() + forward * m_ShockwaveSettings.ForwardOffset +
        Vector3::UnitY * (m_ShockwaveSettings.Height * 0.5f);
    shockwave->cylinder.Radius = m_ShockwaveSettings.Radius;
    shockwave->cylinder.Height = m_ShockwaveSettings.Height;
    shockwave->Attack = m_ShockwaveSettings.Attack;
}

void LucianCharacter::UpdateAttackColliders()
{
    UpdateShockwaveCollider();
    // 溜め段階で変わる攻撃も含め、現在のActionが与える攻撃を使う。
    const AttackSettings* attackSettings = m_ActionController.GetActiveAttack();
    const bool isActive = attackSettings && m_AttackWindow.IsActive();
    const LucianActionTable::LucianAttackShape shape = isActive ? m_AttackWindow.Shape : LucianActionTable::LucianAttackShape::None;

    if (LucianActionTable::IsAreaShape(shape))
    {
        UpdateAttackAreaCollider(*attackSettings);
    }
    else if (Collider* area = FindCollider(m_AttackAreaColliderId))
    {
        area->IsEnabled = false;
    }

    // 回転攻撃の剣と分身の剣は描画だけ。本体の剣の判定は Sword の形で、剣が見えている間だけ開く。
    BoundingCapsule capsule;
    if (shape != LucianActionTable::LucianAttackShape::Sword || m_SwordSlashes.IsOriginalSwordHidden() ||
        !m_Sword.TryGetBladeCapsule(m_AttackWindow.SwordRadius, capsule))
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

bool LucianCharacter::IsJustEvading() const
{
    const ActionState state = m_ActionController.GetActionState();
    return state == ActionState::JustEvade || state == ActionState::JustEvadeAttack;
}

void LucianCharacter::UpdateCombatColliders()
{
    const BoundingCapsule& capsule = GetMovement().GetCapsule();
    const ActionState actionState = m_ActionController.GetActionState();
    // 回避は最短の長さの間だけ無敵。伸ばした分は通常どおり被弾する。
    const bool isDashInvincible = IsAlive() && !m_AnimationController.IsPreviewing() && m_ActionController.IsDashInvincible();
    const bool isGroundDash = actionState == ActionState::DashForward || actionState == ActionState::DashBackward;
    const bool isEvadeProtected = IsJustEvading() || m_PostEvadeInvincibilityRemainingSeconds > 0.0f;
    if (Collider* hurt = FindCollider(m_HurtColliderId))
    {
        hurt->capsule = capsule;
        // 溜めきった重攻撃の詰め寄りの間も無敵（振りに入ったら戻る）。
        hurt->IsEnabled = IsAlive() && !m_AnimationController.IsPreviewing() && !isDashInvincible && !isEvadeProtected &&
            !m_ActionController.IsHeavyRushing();
    }
    // 精密回避は地上の回避の無敵の間だけ判定する（空中回避は精密回避を持たない）。
    if (Collider* just = FindCollider(m_JustEvadeColliderId))
    {
        just->sphere = {(capsule.StartPoint + capsule.EndPoint) * 0.5f, capsule.Radius * m_JustEvadeSettings.RadiusScale};
        just->IsEnabled = isGroundDash && isDashInvincible;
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

    // 同じ回避で同時に触れた別の攻撃は記録しない。
    if (!event.Other)
    {
        if (const std::shared_ptr<BulletManager> bullets = BulletManager::GetInstance())
        {
            bullets->RecordJustEvade(event.OtherColliderId, GetId(), m_JustEvadeSettings.IsEvadedAttackIgnored);
        }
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
}

void LucianCharacter::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
{
    if (!IsAlive() || ownCollider.kind != ColliderKind::Attack || otherCollider.kind != ColliderKind::Hurt)
    {
        return;
    }
    if (m_AnimationController.IsPreviewing()) return;

    CharacterBase* character = dynamic_cast<CharacterBase*>(&other);
    if (!character || !character->IsAlive() || !IsEnemyOf(*character)) return;

    const Vector3 targetCenter = otherCollider.GetCenter();
    const bool isAttackArea = ownColliderId == m_AttackAreaColliderId;
    // 反撃の Launch：捕まえた敵を主役と同じ高さへ浮かせるだけで、攻撃は与えない。
    if (isAttackArea && m_AttackWindow.AreaMode == AttackAreaMode::Launch)
    {
        if (std::find(m_JustEvadeLiftedIds.begin(), m_JustEvadeLiftedIds.end(), other.GetId()) != m_JustEvadeLiftedIds.end()) return;

        if (IsBlockedByStage(targetCenter)) return;

        const LucianJustEvadeAttackSettings& lift = m_ActionSettings.JustEvadeAttackLift;
        character->StartLift(lift.RiseHeight, lift.RiseSeconds, lift.EnemyFallSeconds - lift.RiseSeconds);
        m_JustEvadeLiftedIds.push_back(other.GetId());
        return;
    }

    // Actionが変わったら命中記録を消す。多段攻撃は HitboxOn ごとにも消す。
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
    if (IsBlockedByStage(targetCenter)) return;

    m_MeleeHitObjectIds.push_back(other.GetId());
    // 方向は命中時に確定する。剣は自身の前方、範囲攻撃は自身から相手への向き。
    Vector3 direction = Vector3::TransformNormal(Vector3::Forward, GetTransform().GetWorldMatrix());
    if (isAttackArea)
    {
        direction = targetCenter - GetTransform().GetPosition();
    }
    else if (ownColliderId == m_ShockwaveColliderId)
    {
        // 爆発の中心から外向きに、水平へ飛ばす。
        direction = targetCenter - ownCollider.cylinder.Center;
        direction.y = 0.0f;
    }
    HitInfo hit = MakeHitInfo(ownCollider, otherCollider, direction);
    character->TakeHit(hit);
    const Vector3 knockbackVelocity = character->GetMovement().GetKnockbackVelocity();
    // 本体の剣を振る形は、剣の振りの向きで命中効果を出す。
    const bool isSwordSwung = ownColliderId == m_SwordColliderId ||
        (isAttackArea && LucianActionTable::IsSwordSwung(m_AttackWindow.Shape));
    if (isSwordSwung)
    {
        EmitSwordHitEffect(ownCollider, otherCollider, m_Sword.GetSwingDirection(), knockbackVelocity);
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
        EmitSwordHitEffect(ownCollider, otherCollider, across, knockbackVelocity);
    }
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("robot_get_hit_01");
    }
}

void LucianCharacter::EmitSwordHitEffect(const Collider& swordCollider, const Collider& hurtCollider, const Vector3& direction,
    const Vector3& knockbackVelocity)
{
    if (!m_SwordHitEmitter) return;

    // 命中位置は相手の体の中心軸上で、高さは剣身が最も近づいた所。火花は体の内側から外へ抜けて見える。
    // 軸を持たない形は相手の中心を使う。
    Vector3 position = hurtCollider.GetCenter();
    if (swordCollider.type == ColliderType::Capsule && hurtCollider.type == ColliderType::Capsule)
    {
        const Segment blade{swordCollider.capsule.StartPoint, swordCollider.capsule.EndPoint};
        const Segment axis{hurtCollider.capsule.StartPoint, hurtCollider.capsule.EndPoint};
        float bladeT = 0.0f;
        float axisT = 0.0f;
        Vector3 bladePoint;
        ClosestPtSegmentSegment(blade, axis, bladeT, axisT, bladePoint, position);
    }
    m_SwordHitEmitter->SetDirection(direction);
    // 吹き飛ぶ相手に火花を置き去りにしないよう、ノックバックの速度を渡す。足す割合は各層の inheritVelocity。
    m_SwordHitEmitter->SetVelocity(knockbackVelocity);
    m_SwordHitEmitter->EmitAt(position);
}

// 壁の向こうへ判定が届いても、遮蔽物越しには命中させない。自身の位置を相手の中心の高さへ合わせて調べる。
bool LucianCharacter::IsBlockedByStage(const Vector3& targetCenter) const
{
    Segment trace;
    trace.StartPoint = GetTransform().GetPosition();
    trace.StartPoint.y = targetCenter.y;
    trace.EndPoint = targetCenter;
    float hitT = 1.0f;
    return m_Collision.RaycastStage(trace, hitT) && hitT < 1.0f;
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

void LucianCharacter::OnBodyPushed()
{
    // 装備の描画座標だけを同期し、Actionや攻撃イベントを再実行しない。
    UpdateWeapons(0.0f);
    UpdateAttackColliders();
}

void LucianCharacter::UpdateWeapons(float deltaTime, const Vector3& podAimInput)
{
    const Transform& transform = GetTransform();
    // 回転攻撃の間も子機は回転につられず、回転の外側の向きを基準に付いてくる。
    const float followYaw = m_ActionController.GetFollowYaw();
    const AreaMovementSettings& movement = GetMovement().GetAreaMovementSettings();
    const bool is2D = movement.Mode == AreaMovementMode::SideAxis || movement.Mode == AreaMovementMode::TopDown2D;
    const Camera* camera = GetGameplayCamera();
    // 3D の子機の付く位置は、主角の向きではなくカメラの視線を基準にする（画面の左右・手前）。
    const Vector3 view = camera ? camera->GetTarget() - camera->GetPosition() : Vector3::Zero;
    float droneYaw = followYaw;
    if (view.x * view.x + view.z * view.z > 1.0e-6f)
    {
        droneYaw = std::atan2(-view.x, -view.z);
    }
    std::optional<Vector3> aimPosition = GetLockOnTargetPosition();
    const bool isLockedOn = aimPosition.has_value();
    std::optional<Segment> aimRay;
    Vector3 orbitDirection = Vector3::Zero;
    Vector3 planeNormal = Vector3::Up;
    bool isOnOrbit2D = false;
    if (is2D)
    {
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
        // 非ロック時は射線を使わず、子機の現在位置からスティック方向の遠点を狙う。機首と弾がスティック方向と平行になる。
        if (!aimPosition)
        {
            aimPosition = m_Drone.GetTransform().GetPosition() + orbitDirection * m_Drone.GetAimRayDistance();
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
            m_Collision.RaycastStage(ray, stageT);
            const float enemyT = FindDroneAimEnemyHitT(*this, m_Objects, ray);
            return Vector3::Lerp(ray.StartPoint, ray.EndPoint, std::min(stageT, enemyT));
        };
        const Vector3 hitPosition = findHit(*aimRay);
        // 主役の正面（水平）へも射線を打ち、その命中点と画面中央の命中点を補間して切り替えの跳びを避ける。
        Vector3 origin = transform.GetPosition();
        origin.y = m_Drone.GetTransform().GetPosition().y;
        const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(followYaw));
        const Vector3 forwardHit = findHit(Segment{origin, origin + forward * m_Drone.GetAimRayDistance()});
        aimPosition = Vector3::Lerp(forwardHit, hitPosition, m_DroneAimBlend);
    }
    if (m_ActionController.GetActionState() == ActionState::PodHold && m_LeftHandNodeIndex >= 0)
    {
        // 子機を掴むActionの間は、左手の現在位置へ飛び、届いたら手に付く。
        const Matrix handWorld = m_AnimationController.GetNodeModelMatrix(m_LeftHandNodeIndex) * transform.GetWorldMatrix();
        m_Drone.UpdateGrab(handWorld.Translation(), transform.GetRotation().y, deltaTime, aimPosition ? &*aimPosition : nullptr);
    }
    else if (isOnOrbit2D && aimPosition)
    {
        m_Drone.Update2D(transform.GetPosition(), orbitDirection, planeNormal, deltaTime, *aimPosition);
    }
    else
    {
        // 2D の待機中は 3D と同じ追従で、主役の向きを基準に後方へ付く。
        m_Drone.Update(transform.GetPosition(), GetMovement().GetVelocity(), is2D ? followYaw : droneYaw, deltaTime,
            aimPosition ? &*aimPosition : nullptr);
    }
    UpdateDroneCameraPivot(droneYaw, is2D, isLockedOn, deltaTime);
    const Matrix characterWorld = m_ActionController.GetSpinAttackLeanWorld(transform.GetWorldMatrix());
    m_SwordSlashes.Update(characterWorld, deltaTime, m_Sword);
    if (m_SwordSlashes.IsOriginalSwordHidden()) return;

    // 剣を振る形の判定窓が開いている間だけ、剣の軌跡を引く。
    const bool isTrailDrawn = m_AttackWindow.IsActive() && LucianActionTable::IsSwordSwung(m_AttackWindow.Shape);
    m_Sword.SetTrailStrength(isTrailDrawn ? std::optional<HitStrength>(m_AttackWindow.Strength) : std::nullopt);
    // Animator の現在姿勢を渡す。武器側はキャラクターや入力を読み取らない。
    m_Sword.Update(
        characterWorld,
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetGripNodeIndex()),
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetBackNodeIndex()),
        IsCombatModeActive(),
        deltaTime);
}

void LucianCharacter::UpdateDroneCameraPivot(float droneYaw, bool is2D, bool isLockedOn, float deltaTime)
{
    // 上を向く間は、主角の体に視界を塞がれないよう、カメラの支点を子機のほうへゆっくり寄せる。
    const bool isCameraAimingUp = !is2D && !isLockedOn && !m_Drone.IsInHand();
    const float cameraBlendTarget = isCameraAimingUp ? m_DroneAimBlend : 0.0f;
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    m_DroneCameraBlend += (cameraBlendTarget - m_DroneCameraBlend) *
        (1.0f - std::exp(-m_Drone.GetAimCameraFollowSpeed() * safeDeltaTime));
    const Vector3& position = GetTransform().GetPosition();
    m_CameraPivotOffset = (m_Drone.GetCurrentFollowPosition(position, droneYaw) - position) *
        m_DroneCameraBlend;
}

// ===== 特殊運鏡（Camera: イベント） =====
void LucianCharacter::StartCameraShot(const LucianCameraShotSettings& shot, bool isHeldThroughRun)
{
    // 別のフレームで始まった運鏡は置き換え、今の重みを新しい運鏡へ引き継ぐ。同じフレームの運鏡は並べて働かせる。
    if (m_CameraShotFrame != m_CameraFrame || m_CameraShots.empty())
    {
        float carryWeight = 0.0f;
        for (const ActiveCameraShot& active : m_CameraShots)
        {
            carryWeight = std::max(carryWeight, active.Weight);
        }
        m_CameraShots.clear();
        m_CameraShotCarryWeight = carryWeight;
        m_CameraShotFrame = m_CameraFrame;
    }
    ActiveCameraShot active;
    active.Settings = shot;
    active.IsHeldThroughRun = isHeldThroughRun;
    active.StartWeight = m_CameraShotCarryWeight;
    active.Weight = m_CameraShotCarryWeight;
    m_CameraShots.push_back(active);
}

void LucianCharacter::ReleaseCameraShot(CameraShotRelease release)
{
    for (ActiveCameraShot& active : m_CameraShots)
    {
        if (active.IsReleased) continue;
        if (release == CameraShotRelease::ExceptRun && active.IsHeldThroughRun) continue;
        if (release == CameraShotRelease::RunOnly && !active.IsHeldThroughRun) continue;

        active.IsReleased = true;
        active.Seconds = 0.0f;
        active.StartWeight = active.Weight;
    }
}

void LucianCharacter::UpdateCameraShot(float deltaTime)
{
    ++m_CameraFrame;
    for (ActiveCameraShot& active : m_CameraShots)
    {
        const LucianCameraShotSettings& settings = active.Settings;
        active.Seconds += deltaTime;
        if (!active.IsReleased && !active.IsHeldThroughRun && !settings.IsHeldUntilActionEnd &&
            active.Seconds >= settings.BlendInSeconds + settings.HoldSeconds)
        {
            const float overflowSeconds = active.Seconds - (settings.BlendInSeconds + settings.HoldSeconds);
            active.IsReleased = true;
            active.StartWeight = 1.0f;
            active.Seconds = overflowSeconds;
        }
        const float blendSeconds = active.IsReleased ? settings.BlendOutSeconds : settings.BlendInSeconds;
        const float targetWeight = active.IsReleased ? 0.0f : 1.0f;
        float ratio = (blendSeconds > 0.0f) ? std::min(active.Seconds / blendSeconds, 1.0f) : 1.0f;
        ratio = ratio * ratio * (3.0f - 2.0f * ratio);
        active.Weight = active.StartWeight + (targetWeight - active.StartWeight) * ratio;
    }
    std::erase_if(m_CameraShots, [](const ActiveCameraShot& active) { return active.IsReleased && active.Weight <= 0.0f; });
}

CameraShotOffset LucianCharacter::GetCameraShotOffset() const
{
    CameraShotOffset total{};
    for (const ActiveCameraShot& active : m_CameraShots)
    {
        const CameraShotOffset& offset = active.Settings.Offset;
        const float weight = active.Weight;
        total.Position += offset.Position * weight;
        total.LookAt += offset.LookAt * weight;
        total.ArmLength += offset.ArmLength * weight;
        total.FieldOfViewDegrees += offset.FieldOfViewDegrees * weight;
        total.YawDegrees += offset.YawDegrees * weight;
        total.PitchDegrees += offset.PitchDegrees * weight;
    }
    return total;
}

// ===== 顔 SDF の設定とキャラクター描画 =====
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

void LucianCharacter::Draw()
{
    if (!m_Model || !m_Shader) return;

    const float deathOpacity = (IsAlive() ? 1.0f : m_DeathOpacity) * m_PresentationOpacity;
    if (deathOpacity <= 0.0f) return;

    // 剣と無人機にも同じフェードを渡し、付属物の見え方を揃える。
    const AlphaDitherParams params = ResolveCameraDitherParams(m_CameraInteraction.GetSettings(), m_AlphaDitherParams);
    const float cameraOpacity = m_CameraInteraction.GetOpacity() * deathOpacity;
    const Matrix hitWorld = m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld());
    const Matrix swayOffset = GetPodHoldSwayOffset(hitWorld);
    const Matrix gripShakeOffset = GetPodHoldGripShakeOffset(hitWorld);
    const Matrix modelWorld = hitWorld * swayOffset;
    if (!IsHiddenByJustEvadeAttack())
    {
        ModelDrawSettings settings;
        settings.AlphaDither = params;
        settings.CameraOpacity = cameraOpacity;
        settings.IsDoubleSided = true;
        const FaceSDFDrawData face = GetFaceSDFDrawData(modelWorld);
        const MeshRenderer* skirtMesh = m_SkirtCloth.GetRenderMesh();
        ModelRenderer::Draw(*m_Model, *m_Shader, modelWorld, m_Appearance, settings,
            m_SkinningPalette, m_AnimationController.GetBoneMatrices(), {m_SkirtMeshIndex, skirtMesh}, face);
    }
    m_Sword.DrawCopies(m_SwordSlashes.GetActivePoses(), params, cameraOpacity);
    if (!m_SwordSlashes.IsOriginalSwordHidden())
    {
        m_Sword.Draw(params, cameraOpacity, gripShakeOffset * swayOffset);
    }
    m_Drone.Draw(params, cameraOpacity, gripShakeOffset);
}

// ===== ドローン攻撃・ダメージ・死亡処理 =====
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

// ===== シャドウマップ用のキャラクター描画 =====
void LucianCharacter::DrawShadow()
{
    if (!m_Model || !m_Shader) return;

    const float deathOpacity = (IsAlive() ? 1.0f : m_DeathOpacity) * m_PresentationOpacity;
    if (deathOpacity <= 0.0f) return;

    // 髪・服は両面を投影し、更新済みの骨姿勢をそのまま使う。
    const MeshRenderer* skirtMesh = m_SkirtCloth.GetRenderMesh();
    const Matrix hitWorld = m_ActionController.GetSpinAttackLeanWorld(GetHitModelWorld());
    const Matrix swayOffset = GetPodHoldSwayOffset(hitWorld);
    const Matrix gripShakeOffset = GetPodHoldGripShakeOffset(hitWorld);
    if (!IsHiddenByJustEvadeAttack())
    {
        ModelRenderer::DrawShadow(*m_Model, *m_Shader, hitWorld * swayOffset,
            m_SkinningPalette, m_AnimationController.GetBoneMatrices(), {m_SkirtMeshIndex, skirtMesh}, true);
    }
    m_Sword.DrawCopiesShadow(m_SwordSlashes.GetActivePoses());
    if (!m_SwordSlashes.IsOriginalSwordHidden())
    {
        m_Sword.DrawShadow(gripShakeOffset * swayOffset);
    }
    m_Drone.DrawShadow(gripShakeOffset);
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
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Effect &&
                !ParticleEffectPresets::Preload(std::string(GetLucianActionEventResourceName(event.Name)), cancelled, error)) return false;
        }
        for (const LucianChargeLevelSettings& level : actionSettings.ChargeLevels)
        {
            if (!level.RushEffect.empty() && !ParticleEffectPresets::Preload(level.RushEffect, cancelled, error)) return false;
        }
    }
    if (!data.Sword.HitEffect.empty() && !ParticleEffectPresets::Preload(data.Sword.HitEffect, cancelled, error)) return false;
    const std::string& droneHitEffect = data.Drone.Shooting.HitEffect;
    if (!droneHitEffect.empty() && !ParticleEffectPresets::Preload(droneHitEffect, cancelled, error)) return false;
    const std::string& droneMuzzleEffect = data.Drone.Shooting.MuzzleEffect;
    if (!droneMuzzleEffect.empty() && !ParticleEffectPresets::Preload(droneMuzzleEffect, cancelled, error)) return false;

    return ParticleEffectPresets::Preload(data.Death.Effect, cancelled, error) &&
        LucianSword::PreloadResources(cancelled, error) && LucianSwordTrail::PreloadResources(cancelled, error) &&
        LucianAfterimages::PreloadResources(cancelled, error) &&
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
    m_LockOn.Clear();
    m_JustEvadeMessageRemainingSeconds = 0.0f;
    m_PostEvadeInvincibilityRemainingSeconds = 0.0f;
    m_ActionController.StopSlowMotion();
    m_MeleeHitObjectIds.clear();
    SetInputEnabled(false);
    SetGameplayCamera(nullptr);
    UpdateAttackColliders();
    return true;
}

void LucianCharacter::UpdateVictory(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f || !IsAlive()) return;

    const StageCollisionData& stage = m_Collision.CollectStageCollision();
    // 空中で触れても地形には着地させる。戦闘入力・攻撃イベント・射撃は更新しない。
    GetMovement().Update(GetTransform(), stage, Vector3::Zero, false, deltaTime);
    m_AnimationController.Update(deltaTime);
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetTransform(), stage, deltaTime);
    UpdateEarSprings(deltaTime);
    UpdateSkirt(deltaTime);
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

void LucianCharacter::ResetActionPresentation(const Transform& transform)
{
    m_IsActionPresentationActive = true;
    m_PresentationInput = {};
    m_ActionController.CancelActionAndStopMovement();
    StopEventEffects();
    SetTransform(transform);
    SetMode(Mode::Combat);
}
