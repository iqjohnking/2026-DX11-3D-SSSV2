#include "Object/Character/Lucian/Combat/LucianAttackColliders.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Collision/CollisionGeometry.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailSettings.h"
#include "Object/Character/Lucian/Equipment/LucianSword.h"
#include "Object/ObjectBase.h"
#include "Object/Transform.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 範囲攻撃の直立カプセル。水平の半径を保ち、高さが直径に満たなければ球になる。
    BoundingCapsule MakeVerticalCapsule(const Vector3& center, float radius, float height)
    {
        const float halfAxis = std::max(0.0f, height * 0.5f - radius);
        return {center - Vector3::UnitY * halfAxis, center + Vector3::UnitY * halfAxis, radius};
    }
}

// ===== 準備 =====

void LucianAttackColliders::Initialize(const LucianShockwaveSettings& airHeavyShockwave, const LucianShockwaveSettings& slamShockwave)
{
    m_AirHeavyShockwave = airHeavyShockwave;
    m_SlamShockwave = slamShockwave;
    Collider area;
    area.shape = ColliderShape::Capsule;
    area.type = ColliderType::Hitbox;
    area.IsEnabled = false;
    m_AreaColliderId = m_Owner.AddCollider(std::move(area)).GetId();
    Collider shockwaveCollider;
    shockwaveCollider.shape = ColliderShape::Capsule;
    shockwaveCollider.type = ColliderType::Hitbox;
    shockwaveCollider.IsEnabled = false;
    m_ShockwaveColliderId = m_Owner.AddCollider(std::move(shockwaveCollider)).GetId();
    Collider beam;
    beam.shape = ColliderShape::Capsule;
    beam.type = ColliderType::Hitbox;
    beam.IsEnabled = false;
    m_BeamColliderId = m_Owner.AddCollider(std::move(beam)).GetId();
}

// ===== 開始 =====

void LucianAttackColliders::OpenWindow(LucianActionTable::LucianAttackShape shape, const LucianActionSettings& settings)
{
    using LucianActionTable::LucianAttackShape;
    if (shape == LucianAttackShape::None) return;
    // 剣を振る形は剣身の太さで判定と軌跡を作る。太さが不正なら窓を開かない。
    const float radius = settings.AttackHitboxRadius;
    if (LucianActionTable::IsSwordSwung(shape) && (!std::isfinite(radius) || radius <= 0.0f)) return;

    // 範囲攻撃は新しい判定窓で、同じ相手へ再び命中できるようにする。
    if (LucianActionTable::IsAreaShape(shape))
    {
        m_HitTargets.Clear();
    }
    m_Window.Shape = shape;
    m_Window.Mode = AreaMode::Damage;
    m_Window.SwordRadius = radius;
    // Actionが軌跡を指定していなければ、攻撃の強さの軌跡を使う。
    m_Window.TrailStyleName = settings.SwordTrail;
    if (m_Window.TrailStyleName.empty())
    {
        m_Window.TrailStyleName = LucianSwordTrailStyleSet::GetStrengthName(settings.Attack.Strength);
    }
    m_Window.IsOpen = m_Window.IsPassedThisFrame = true;
}

void LucianAttackColliders::BeginLaunch()
{
    m_LiftedTargets.Clear();
    // 捕まえた敵を浮かせるため、このフレームだけ判定を出す。
    m_Window = {};
    m_Window.Shape = LucianActionTable::LucianAttackShape::CounterArea;
    m_Window.Mode = AreaMode::Launch;
    m_Window.IsPassedThisFrame = true;
}

void LucianAttackColliders::BeginPull()
{
    // 同じ敵を一度だけ引き寄せるため、記録を消してから、このフレームだけ判定を出す。
    m_PulledTargets.Clear();
    m_Window = {};
    m_Window.Shape = LucianActionTable::LucianAttackShape::AirCounterArea;
    m_Window.Mode = AreaMode::Pull;
    m_Window.IsPassedThisFrame = true;
}

void LucianAttackColliders::FireShockwave(LucianActionState actionState)
{
    m_HitTargets.Clear();
    m_PendingShockwave = (actionState == LucianActionState::SlamAttack) ? &m_SlamShockwave : &m_AirHeavyShockwave;
}

// ===== 毎フレーム =====

void LucianAttackColliders::Update(const AttackSettings* activeAttack, const Transform& transform, const BoundingCapsule& body,
    const LucianSword& sword, bool isOriginalSwordHidden, const LucianActionSettingsSet& actionSettings,
    const std::optional<BoundingCapsule>& beam)
{
    UpdateShockwave(transform);
    const bool isActive = activeAttack && m_Window.IsActive();
    const LucianActionTable::LucianAttackShape shape = isActive ? m_Window.Shape : LucianActionTable::LucianAttackShape::None;

    if (LucianActionTable::IsAreaShape(shape))
    {
        UpdateArea(*activeAttack, transform, body, actionSettings);
    }
    else if (Collider* area = m_Owner.FindCollider(m_AreaColliderId))
    {
        area->IsEnabled = false;
    }

    if (Collider* beamCollider = m_Owner.FindCollider(m_BeamColliderId))
    {
        beamCollider->IsEnabled = shape == LucianActionTable::LucianAttackShape::Beam && beam.has_value();
        if (beamCollider->IsEnabled)
        {
            beamCollider->capsule = *beam;
            beamCollider->Attack = *activeAttack;
        }
    }

    // 回転攻撃の剣と分身の剣は描画だけ。本体の剣の判定は Sword の形で、剣が見えている間だけ開く。
    BoundingCapsule capsule;
    if (shape != LucianActionTable::LucianAttackShape::Sword || isOriginalSwordHidden ||
        !sword.TryGetBladeCapsule(m_Window.SwordRadius, capsule))
    {
        if (Collider* attack = m_Owner.FindCollider(m_SwordColliderId))
        {
            attack->IsEnabled = false;
        }
        return;
    }
    Collider* attack = m_Owner.FindCollider(m_SwordColliderId);
    if (!attack)
    {
        Collider collider;
        collider.shape = ColliderShape::Capsule;
        collider.type = ColliderType::Hitbox;
        m_SwordColliderId = m_Owner.AddCollider(std::move(collider)).GetId();
        attack = m_Owner.FindCollider(m_SwordColliderId);
    }
    if (!attack) return;

    attack->capsule = capsule;
    attack->Attack = *activeAttack;
    attack->IsEnabled = true;
}

// ===== 終了 =====

void LucianAttackColliders::Close()
{
    m_Window.IsOpen = m_Window.IsPassedThisFrame = false;
    m_PendingShockwave = nullptr;
    for (const ColliderId id : {m_SwordColliderId, m_AreaColliderId, m_ShockwaveColliderId, m_BeamColliderId})
    {
        if (Collider* collider = m_Owner.FindCollider(id))
        {
            collider->IsEnabled = false;
        }
    }
}

// ===== 細部 =====

LucianAttackColliders::HitKind LucianAttackColliders::GetHitKind(ColliderId ownColliderId) const
{
    if (ownColliderId == m_AreaColliderId)
    {
        if (m_Window.Mode == AreaMode::Launch) return HitKind::Launch;
        if (m_Window.Mode == AreaMode::Pull) return HitKind::Pull;
        return HitKind::Area;
    }
    if (ownColliderId == m_ShockwaveColliderId) return HitKind::Shockwave;
    if (ownColliderId == m_BeamColliderId) return HitKind::Beam;
    if (ownColliderId == m_SwordColliderId) return HitKind::Sword;
    return HitKind::None;
}

std::string_view LucianAttackColliders::GetTrailStyleName() const
{
    // 剣を振る形なら、このフレームの途中で閉じた窓も軌跡に使う。
    if (!m_Window.IsActive() || !LucianActionTable::IsSwordSwung(m_Window.Shape)) return {};

    return m_Window.TrailStyleName;
}

HitTargetRecord& LucianAttackColliders::GetHitTargets(std::uint64_t actionInstanceId)
{
    // Actionが変わったら命中記録を消す。多段攻撃は HitboxOn ごとにも消す。
    if (m_HitActionInstanceId != actionInstanceId)
    {
        m_HitActionInstanceId = actionInstanceId;
        m_HitTargets.Clear();
    }
    return m_HitTargets;
}

void LucianAttackColliders::UpdateArea(const AttackSettings& attack, const Transform& transform, const BoundingCapsule& body,
    const LucianActionSettingsSet& actionSettings)
{
    Collider* area = m_Owner.FindCollider(m_AreaColliderId);
    if (!area) return;

    using LucianActionTable::LucianAttackShape;
    if (m_Window.Shape == LucianAttackShape::SpinArea)
    {
        area->shape = ColliderShape::Capsule;
        // 回転や傾きに関係なく、体の中心に体の高さのカプセルを置く。
        area->capsule = MakeVerticalCapsule((body.StartPoint + body.EndPoint) * 0.5f,
            actionSettings.SpinAttack.AttackHitboxRadius,
            std::abs(body.EndPoint.y - body.StartPoint.y) + 2.0f * body.Radius);
    }
    else
    {
        const bool isAirCounter = m_Window.Shape == LucianAttackShape::AirCounterArea;
        SetCounterAreaShape(*area, isAirCounter, transform.GetPosition(), body, actionSettings);
    }
    area->Attack = attack;
    area->IsEnabled = true;
}

void LucianAttackColliders::SetCounterAreaShape(Collider& area, bool isAirCounter, const Vector3& position,
    const BoundingCapsule& body, const LucianActionSettingsSet& settings)
{
    if (isAirCounter)
    {
        area.shape = ColliderShape::Sphere;
        area.sphere = {(body.StartPoint + body.EndPoint) * 0.5f, settings.AirCounterPull.Radius};
        return;
    }

    // 地上の反撃は足元を中心に、上下へ同じ高さだけ広げる。
    const LucianJustEvadeAttackSettings& lift = settings.JustEvadeAttackLift;
    area.shape = ColliderShape::Capsule;
    area.capsule = MakeVerticalCapsule(position, lift.Radius, lift.VerticalRange * 2.0f);
}

void LucianAttackColliders::UpdateShockwave(const Transform& transform)
{
    Collider* shockwave = m_Owner.FindCollider(m_ShockwaveColliderId);
    if (!shockwave) return;

    // 要求された次の更新で一フレームだけ開く。中心は足元から高さの半分上。
    shockwave->IsEnabled = m_PendingShockwave != nullptr;
    if (!m_PendingShockwave) return;

    const LucianShockwaveSettings& settings = *m_PendingShockwave;
    m_PendingShockwave = nullptr;
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, transform.GetMatrix());
    forward.y = 0.0f;
    if (forward.LengthSquared() > 1.0e-6f)
    {
        forward.Normalize();
    }
    shockwave->capsule = MakeVerticalCapsule(transform.GetPosition() + forward * settings.ForwardOffset +
        Vector3::UnitY * (settings.Height * 0.5f), settings.Radius, settings.Height);
    shockwave->Attack = settings.Attack;
}
