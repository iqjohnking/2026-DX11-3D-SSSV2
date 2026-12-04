#include "Object/Character/Lucian/Combat/LucianAttackColliders.h"

#include <cmath>
#include <utility>

#include "Collision/CollisionGeometry.h"
#include "Object/Character/Lucian/Equipment/LucianSword.h"
#include "Object/ObjectBase.h"
#include "Object/Transform.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

void LucianAttackColliders::Initialize(const LucianAirHeavyShockwaveSettings& shockwave)
{
    m_ShockwaveSettings = shockwave;
    Collider area;
    area.type = ColliderType::Cylinder;
    area.kind = ColliderKind::Attack;
    area.IsEnabled = false;
    m_AreaColliderId = m_Owner.AddCollider(std::move(area)).GetId();
    Collider shockwaveCollider;
    shockwaveCollider.type = ColliderType::Cylinder;
    shockwaveCollider.kind = ColliderKind::Attack;
    shockwaveCollider.IsEnabled = false;
    m_ShockwaveColliderId = m_Owner.AddCollider(std::move(shockwaveCollider)).GetId();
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
    m_Window.Strength = settings.Attack.Strength;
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

void LucianAttackColliders::FireShockwave()
{
    m_HitTargets.Clear();
    m_IsShockwavePending = true;
}

// ===== 毎フレーム =====

void LucianAttackColliders::Update(const AttackSettings* activeAttack, const Transform& transform, const BoundingCapsule& body,
    const LucianSword& sword, bool isOriginalSwordHidden, const LucianActionSettingsSet& actionSettings)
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
        collider.type = ColliderType::Capsule;
        collider.kind = ColliderKind::Attack;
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
    m_IsShockwavePending = false;
    for (const ColliderId id : {m_SwordColliderId, m_AreaColliderId, m_ShockwaveColliderId})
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
    if (ownColliderId == m_AreaColliderId) return m_Window.Mode == AreaMode::Launch ? HitKind::Launch : HitKind::Area;
    if (ownColliderId == m_ShockwaveColliderId) return HitKind::Shockwave;
    if (ownColliderId == m_SwordColliderId) return HitKind::Sword;
    return HitKind::None;
}

std::optional<HitStrength> LucianAttackColliders::GetTrailStrength() const
{
    // 剣を振る形の判定窓が開いている間だけ、剣の軌跡を引く。
    const bool isTrailDrawn = m_Window.IsActive() && LucianActionTable::IsSwordSwung(m_Window.Shape);
    return isTrailDrawn ? std::optional<HitStrength>(m_Window.Strength) : std::nullopt;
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

    if (m_Window.Shape == LucianActionTable::LucianAttackShape::SpinArea)
    {
        // 回転や傾きに関係なく、体の高さに合わせた円柱で判定する。
        area->cylinder.Center = (body.StartPoint + body.EndPoint) * 0.5f;
        area->cylinder.Radius = actionSettings.SpinAttack.AttackHitboxRadius;
        area->cylinder.Height = std::abs(body.EndPoint.y - body.StartPoint.y) + 2.0f * body.Radius;
    }
    else
    {
        // 反撃の円柱は足元を中心に、上下へ同じ高さだけ広げる。
        const LucianJustEvadeAttackSettings& lift = actionSettings.JustEvadeAttackLift;
        area->cylinder.Center = transform.GetPosition();
        area->cylinder.Radius = lift.Radius;
        area->cylinder.Height = lift.VerticalRange * 2.0f;
    }
    area->Attack = attack;
    area->IsEnabled = true;
}

void LucianAttackColliders::UpdateShockwave(const Transform& transform)
{
    Collider* shockwave = m_Owner.FindCollider(m_ShockwaveColliderId);
    if (!shockwave) return;

    // 要求された次の更新で一フレームだけ開く。足元の高さが底で、円柱の中心は高さの半分上。
    shockwave->IsEnabled = m_IsShockwavePending;
    if (!m_IsShockwavePending) return;

    m_IsShockwavePending = false;
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, transform.GetWorldMatrix());
    forward.y = 0.0f;
    if (forward.LengthSquared() > 1.0e-6f)
    {
        forward.Normalize();
    }
    shockwave->cylinder.Center = transform.GetPosition() + forward * m_ShockwaveSettings.ForwardOffset +
        Vector3::UnitY * (m_ShockwaveSettings.Height * 0.5f);
    shockwave->cylinder.Radius = m_ShockwaveSettings.Radius;
    shockwave->cylinder.Height = m_ShockwaveSettings.Height;
    shockwave->Attack = m_ShockwaveSettings.Attack;
}
