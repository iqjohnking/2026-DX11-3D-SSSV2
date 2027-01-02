// LucianCharacter の当たり判定の更新と、衝突・命中・被弾の処理。
#include "Object/Character/Lucian/LucianCharacter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <span>

#include "Audio/SoundManager.h"
#include "Core/CombatFeedback.h"
#include "Core/JustEvadeFeedback.h"
#include "Collision/Collider.h"
#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"
#include "Object/ObjectManager.h"
#include "Object/Character/EnemyBase.h"
#include "Object/Character/EnemyManager.h"

// ===== 毎フレームの判定の更新 =====

void LucianCharacter::UpdateAttackColliders()
{
    // 溜め段階で変わる攻撃も含め、現在のActionが与える攻撃を使う。
    const std::optional<BoundingCapsule> beam = m_DroneBeam ?
        m_DroneBeam->GetAttackCapsule(m_ActionSettings.DroneBeam.AttackHitboxRadius) : std::nullopt;
    m_AttackColliders.Update(m_ActionController.GetActiveAttack(), GetWorldTransform(), GetMovement().GetCapsule(),
        m_Sword, m_PhantomSwords.IsOriginalSwordHidden(), m_ActionSettings, beam);
}

void LucianCharacter::UpdateHurtAndEvadeColliders()
{
    const BoundingCapsule& capsule = GetMovement().GetCapsule();
    const std::optional<BoundingCapsule>& startCapsule = m_ActionController.GetDashStartCapsule();
    const ActionState actionState = m_ActionController.GetActionState();

    // 生きていて、アニメーションのプレビュー中でない。
    const bool isPlaying = IsAlive() && !m_AnimationController.IsPreviewing();
    // ダッシュは最短の長さの間だけ無敵。伸ばした分は通常どおり被弾する。
    const bool isDashInvincible = isPlaying && m_ActionController.IsDashInvincible();

    const bool isEvadeProtected = IsJustEvading() || m_PostInvincibilityRemainingSeconds > 0.0f;
    const bool isHitProtected = m_HitInvincibilityRemainingSeconds > 0.0f;
    // 溜めきった重攻撃の詰め寄りの間も無敵（振りに入ったら戻る）。
    const bool isHeavyRushing = m_ActionController.IsHeavyRushing();

    // 子機の光線は、構えてから構えを解き終えるまで無敵。
    const bool isDroneBeamActive = m_ActionController.IsDroneBeamActive();

    const bool isGroundDash = actionState == ActionState::DashForward || actionState == ActionState::DashBackward;
    const bool isAirDash = actionState == ActionState::AirDashForward || actionState == ActionState::AirDashBackward;
    // 空中のジャスト回避は成功すると空中反撃へ移るので、空中反撃の設定があるときだけ受け付ける。
    const bool hasAirCounter = !m_ActionSettings.AirJustEvadeAttack.Phases.empty();

    // ジャストパリィの受付中は無敵。成功した後は、待機と追加の無敵の間も続けて受け付け、次の攻撃も弾く。
    const bool isJustParryOpen = isPlaying && CanJustParry();
    const bool isParryProtected = isJustParryOpen || m_ActionController.IsParryProtected();

    const bool isHurtOpen = isPlaying && !isDashInvincible && !isEvadeProtected && !isHitProtected && !isHeavyRushing &&
        !isDroneBeamActive && !isParryProtected;
    // ジャスト回避の判定は、ダッシュの無敵時間の間だけ開く。同じ判定をジャストパリィの受付にも使う。
    const bool isJustEvadeOpen = isDashInvincible && (isGroundDash || (isAirDash && hasAirCounter));

    if (Collider* hurt = FindCollider(m_HurtColliderId))
    {
        hurt->capsule = capsule;
        hurt->IsEnabled = isHurtOpen;
    }

    if (Collider* just = FindCollider(m_JustEvadeColliderId))
    {
        // ジャスト回避は体の中心の球。ガードは受撃判定の代わりなので、体と同じ大きさにする。
        just->shape = isJustParryOpen ? ColliderShape::Capsule : ColliderShape::Sphere;
        just->capsule = capsule;
        just->sphere = {(capsule.StartPoint + capsule.EndPoint) * 0.5f, capsule.Radius * m_JustEvadeSettings.RadiusScale};
        just->IsEnabled = isJustEvadeOpen || isJustParryOpen;
    }

    if (Collider* justStart = FindCollider(m_JustEvadeStartColliderId))
    {
        justStart->IsEnabled = isJustEvadeOpen && startCapsule.has_value();
        if (justStart->IsEnabled)
        {
            justStart->capsule = *startCapsule;
        }
    }
}

// ===== 当たった時の処理（CollisionSystem と押し合いから） =====

void LucianCharacter::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    for (std::size_t index = 0; index < events.size(); ++index)
    {
        const CollisionEvent& event = events[index];
        // ジャスト回避した攻撃の同じ発動は、ジャスト回避を再び起こさない。設定により受撃判定にも当てない。
        const bool isEvadeSensor = event.OwnColliderId == m_JustEvadeColliderId || event.OwnColliderId == m_JustEvadeStartColliderId;
        const bool isHurt = event.OwnColliderId == m_HurtColliderId;
        if ((isEvadeSensor || (isHurt && m_JustEvadeSettings.IsEvadedAttackIgnored)) &&
            IsEvadedAttack(event.OtherColliderId, event.OtherCollider.Activation))
        {
            responses[index].IsAccepted = false;
            continue;
        }
        if (event.OwnColliderId == m_JustEvadeStartColliderId)
        {
            // 出発位置も体の判定と同じく、攻撃の判定が有効な間ずっと受け付ける。弾だけは体に触れた時に限る。
            const EnemyBase* enemy = dynamic_cast<const EnemyBase*>(event.Other);
            responses[index].IsAccepted = event.OtherCollider.type == ColliderType::Hitbox && enemy && IsEnemyOf(*enemy);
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

    if (CanJustParry())
    {
        // 弾はジャストパリィの成功に数えないので、続く近接攻撃をまだ弾ける。
        if (event.Other)
        {
            OnJustParry(event);
        }
        else
        {
            m_ActionController.FaceParriedAttack(event.SweepMove);
            EmitGuardEffect(m_GuardHitEffect.get(), event.SweepMove);
        }
        return;
    }

    const std::uint64_t actionId = m_ActionController.GetActionInstanceId();
    // 一回のダッシュで複数の弾に触れても、成功演出・イベントは一度だけ。
    if (m_LastJustEvadeActionInstanceId == actionId) return;

    // 同じダッシュで同時に触れた別の攻撃は記録しない。
    m_EvadedAttacks.push_back({event.OtherColliderId, event.OtherCollider.Activation});
    m_LastJustEvadeActionInstanceId = actionId;
    m_PostInvincibilityRemainingSeconds = m_JustEvadeSettings.PostInvincibilitySeconds;
    m_JustEvadeMessageRemainingSeconds = m_JustEvadeSettings.MessageSeconds;
    m_ActionController.NotifyJustEvade(event.Other ? event.Other->GetId() : event.OtherCollider.ShooterId);
    // 波紋は足元ではなく体の高さから広げる。
    CombatFeedback::OnJustEvade(GetWorldPosition() + Vector3(0.0f, 1.0f, 0.0f));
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
        character->StartLift(lift.Strength, lift.RiseHeight, lift.RiseSeconds, lift.EnemyFallSeconds - lift.RiseSeconds);
        lifted.Add(other.GetId());
        return;
    }
    // 空中反撃の Pull：範囲内の敵を主役の手前まで引き寄せるだけで、攻撃は与えない。
    if (hitKind == HitKind::Pull)
    {
        HitTargetRecord& pulled = m_AttackColliders.GetPulledTargets();
        if (pulled.Contains(other.GetId())) return;

        pulled.Add(other.GetId());
        const LucianAirCounterPullSettings& pull = m_ActionSettings.AirCounterPull;
        const BoundingCapsule& playerBody = GetMovement().GetCapsule();
        const Vector3 center = (playerBody.StartPoint + playerBody.EndPoint) * 0.5f;
        const BoundingCapsule& body = character->GetMovement().GetCapsule();
        const Vector3 bodyCenter = (body.StartPoint + body.EndPoint) * 0.5f;
        const Vector3 towardCenter = center - bodyCenter;
        const float distance = towardCenter.Length();
        if (distance <= pull.StopDistance || distance > pull.Radius) return;

        float hitT = 1.0f;
        if (CollisionSystem::GetInstance()->RaycastStage({bodyCenter, center}, hitT) && hitT < 1.0f) return;

        const float travel = std::min(pull.Distance, distance - pull.StopDistance);
        character->StartPull(pull.Strength, towardCenter * (travel / distance), pull.Seconds);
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
    else if (hitKind == HitKind::Beam)
    {
        // 光線は太さがあるので、中心線が通っていても壁の陰の敵には当てない。
        float hitT = 1.0f;
        if (CollisionSystem::GetInstance()->RaycastStage({ownCollider.capsule.StartPoint, targetCenter}, hitT) && hitT < 1.0f) return;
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
    else if (hitKind == HitKind::Beam)
    {
        direction = ownCollider.capsule.EndPoint - ownCollider.capsule.StartPoint;
    }
    HitInfo hit = MakeHitInfo(ownCollider, otherCollider, direction);
    // 多段攻撃で空中の相手を跳ね上げるのは最後の一撃だけ。
    if (m_ActionController.HasRemainingHitbox())
    {
        hit.Attack.AirPopUpHeight = 0.0f;
    }
    const bool isLightCounter = hitKind == HitKind::Sword && m_ActionController.IsWarpSlashActive();
    const ActionState state = m_ActionController.GetActionState();
    const bool isHeavyCounter = hitKind == HitKind::Area &&
        (state == ActionState::JustEvadeAttack || state == ActionState::AirJustEvadeAttack);
    if (isLightCounter && JustEvadeFeedback::Settings.WarpHitStopSeconds > 0.0f)
    {
        hit.Attack.HitStopSeconds = JustEvadeFeedback::Settings.WarpHitStopSeconds;
    }
    const int healthBeforeHit = character->GetHealth();
    character->TakeHit(hit);
    // 切り上げは、倒しきれなかった敵を真上へ浮かせ、追撃できる間だけ空中に留める。
    if (m_ActionController.IsLaunchAttackActive() && character->IsAlive())
    {
        const LucianLaunchSettings& launch = m_ActionSettings.Launch;
        character->StartLift(hit.Attack.Strength, launch.RiseHeight, launch.RiseSeconds, launch.EnemyHoldSeconds);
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
            CombatFeedback::OnSwordKill(swing);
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
    else if (hitKind == HitKind::Beam && m_DroneBeam)
    {
        m_DroneBeam->EmitHitEffect(targetCenter, direction);
    }
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        if (isLightCounter || isHeavyCounter)
        {
            // 多段斬りや複数の敵を巻き込む場合も、最初にダメージを与えた時だけ鳴らす。
            const std::uint64_t actionId = m_ActionController.GetActionInstanceId();
            if (character->GetHealth() >= healthBeforeHit || m_LastCounterSoundActionId == actionId) return;

            m_LastCounterSoundActionId = actionId;
            sounds->PlayOneShot(isHeavyCounter ? "JustEvadeAttack" : "MeleeHit");
            return;
        }
        sounds->PlayOneShot((hit.Attack.Strength == HitStrength::Heavy) ? "MeleeHitHeavy" : "MeleeHit");
    }
}

void LucianCharacter::OnBodyPushed()
{
    // 装備の描画座標だけを同期し、Actionや攻撃イベントを再実行しない。
    UpdateWeapons(0.0f);
    UpdateAttackColliders();
}

// ===== 被弾の反応 =====

// 重さに勝った攻撃は、Actionと先行入力を強制的に中断し、一定時間の無敵を与える。画面の乱れと HUD の揺れは CombatFeedback::OnHit が出す。
void LucianCharacter::ApplyHitReaction(const HitInfo& hit, bool isSurvived)
{
    PlayableCharacterBase::ApplyHitReaction(hit, isSurvived);
    if (GetHitReaction(hit.Attack.Strength, GetHitWeight()) == HitReaction::None) return;

    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot((hit.Attack.Strength == HitStrength::Light) ? "PlayerHitLight" : "PlayerHit");
    }
    if (isSurvived)
    {
        m_HitInvincibilityRemainingSeconds = m_HitInvincibleSeconds;
    }
    m_ActionController.OnKnockback();
}

bool LucianCharacter::CanJustParry() const
{
    return m_ActionController.IsJustParryWindowOpen() || (m_IsParryChainActive && GetMovement().IsGrounded());
}

// 近接攻撃を弾いた時。弾くたびにスローと無敵を数え直し、同時に来た攻撃を一つずつ弾けるようにする。
void LucianCharacter::OnJustParry(const CollisionEvent& event)
{
    m_EvadedAttacks.push_back({event.OtherColliderId, event.OtherCollider.Activation});
    m_PostInvincibilityRemainingSeconds = m_JustEvadeSettings.PostInvincibilitySeconds;
    const bool isFirst = !m_IsParryChainActive;
    m_IsParryChainActive = true;

    const Vector3 attackDirection = GetWorldPosition() - event.Other->GetWorldPosition();
    m_ActionController.FaceParriedAttack(attackDirection);
    EmitGuardEffect(m_JustParryEffect.get(), attackDirection);
    constexpr bool kIsJust = true;
    CombatFeedback::OnGuard(kIsJust);
    // 待機の開始ではなくここで鳴らし、続けて弾いた分も一回ずつ聞こえるようにする。
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("JustParry");
    }
    if (EnemyBase* attacker = dynamic_cast<EnemyBase*>(event.Other))
    {
        attacker->OnAttackParried();
        // 運鏡が映す最初の敵へロックも移し、終わった後に前の敵へ振り戻さない。
        if (isFirst)
        {
            m_LockOn.SwitchTarget(*attacker);
        }
    }
    m_ActionController.NotifyJustParry(event.Other->GetId(), isFirst);
}

// ジャストパリィの受付が終わった後のガード。向きを問わず防ぎ、ダメージの一部だけ受ける。受付の間は受撃判定が閉じ、ここへは来ない。
std::optional<int> LucianCharacter::GuardHit(const HitInfo& hit)
{
    if (!m_ActionController.IsGuarding() || hit.AttackerId == 0) return std::nullopt;

    m_ActionController.FaceGuardedAttack(hit.Direction);
    EmitGuardEffect(m_GuardHitEffect.get(), hit.Direction);
    if (hit.Attack.Type == AttackType::Melee)
    {
        constexpr bool kIsJust = false;
        CombatFeedback::OnGuard(kIsJust);
    }
    return static_cast<int>(std::lround(static_cast<float>(hit.Attack.Damage) * m_ActionSettings.GuardHit.DamageRatio));
}

void LucianCharacter::EmitGuardEffect(ParticleEffect* effect, const Vector3& hitDirection)
{
    if (!effect) return;

    const BoundingCapsule& capsule = GetMovement().GetCapsule();
    Vector3 outward(-hitDirection.x, 0.0f, -hitDirection.z);
    if (outward.LengthSquared() <= 1.0e-6f)
    {
        outward = Vector3::TransformNormal(Vector3::Forward, GetWorldMatrix());
    }
    outward.Normalize();
    effect->SetDirection(outward);
    effect->SetVelocity(Vector3::Zero);
    effect->EmitAt((capsule.StartPoint + capsule.EndPoint) * 0.5f + outward * capsule.Radius);
}

// ===== ジャスト回避の反撃 =====

bool LucianCharacter::IsJustEvading() const
{
    const ActionState state = m_ActionController.GetActionState();
    return state == ActionState::JustEvade || state == ActionState::JustEvadeAttack || state == ActionState::AirJustEvadeAttack ||
        state == ActionState::JustEvadeWarp;
}

CharacterBase* LucianCharacter::FindJustEvadeTarget(std::uint64_t targetId, EvadeTarget priority) const
{
    const auto getCenter = [](const CharacterBase& character)
    {
        const BoundingCapsule& capsule = character.GetMovement().GetCapsule();
        return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    };
    const Vector3 center = getCenter(*this);
    const float maxDistance = m_ActionSettings.JustEvadeWarpMove.MaxDistance;
    CharacterBase* alternate = nullptr;
    CharacterBase* nearest = nullptr;
    float nearestDistanceSquared = maxDistance * maxDistance;
    for (const EnemyManager::Entry& entry : m_Enemies.GetEntries())
    {
        EnemyRobotBase& enemy = *entry.Enemy;
        if (enemy.IsDestroyRequested() || !enemy.IsActive() || !enemy.IsAlive()) continue;

        if (priority == EvadeTarget::Exact && enemy.GetId() != targetId) continue;
        const Vector3 target = getCenter(enemy);
        const float distanceSquared = Vector3::DistanceSquared(center, target);
        if (distanceSquared > maxDistance * maxDistance) continue;

        // 壁の向こうの敵は選ばない。
        float hitT = 1.0f;
        if (CollisionSystem::GetInstance()->RaycastStage({center, target}, hitT)) continue;

        const bool isTarget = enemy.GetId() == targetId;
        const bool isLocked = enemy.GetId() == m_LockOn.GetTargetId();
        if (priority == EvadeTarget::LockFirst ? isLocked : isTarget) return &enemy;
        if (isTarget || isLocked)
        {
            alternate = &enemy;
        }
        if (distanceSquared <= nearestDistanceSquared)
        {
            nearest = &enemy;
            nearestDistanceSquared = distanceSquared;
        }
    }
    return alternate ? alternate : nearest;
}

bool LucianCharacter::CanCounterJustEvadeTarget(CharacterBase& enemy, bool isAirCounter) const
{
    const std::shared_ptr<CollisionSystem> collision = CollisionSystem::GetInstance();
    if (!collision) return false;

    Collider area;
    area.type = ColliderType::Hitbox;
    LucianAttackColliders::SetCounterAreaShape(area, isAirCounter, GetWorldPosition(), GetMovement().GetCapsule(), m_ActionSettings);
    const Vector3 center = area.GetCenter();
    for (const Collider& hurt : enemy.GetColliders())
    {
        if (!FindHitTarget(enemy, area, hurt) || !IsColliding(area, hurt)) continue;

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
    return false;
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

// ===== 細部 =====

bool LucianCharacter::IsEvadedAttack(ColliderId id, std::uint32_t activation) const
{
    return std::ranges::any_of(m_EvadedAttacks, [id, activation](const EvadedAttack& attack)
    {
        return attack.Id == id && attack.Activation == activation;
    });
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

bool LucianCharacter::IsEngaged() const
{
    if (!m_Enemies.IsCombatEnabled()) return false;
    return std::ranges::any_of(m_Enemies.GetEntries(), [](const EnemyManager::Entry& entry)
    {
        const EnemyRobotBase& enemy = *entry.Enemy;
        return !enemy.IsDestroyRequested() && enemy.IsAlive() && enemy.IsAwareOfTarget();
    });
}
