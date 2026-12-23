// LucianCharacter の剣と子機の位置・照準・カメラ基準。
#include "Object/Character/Lucian/LucianCharacter.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

#include "Camera/Camera.h"
#include "Collision/Collider.h"
#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Object/ObjectManager.h"

namespace
{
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
                if (!collider.IsEnabled || collider.type != ColliderType::Hurtbox)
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
}

// 2D の区域で子機が回る平面と向き。UpdateWeapons の間だけ使う。
struct LucianCharacter::DroneOrbit2D
{
    Vector3 Direction = Vector3::Zero;
    Vector3 PlaneNormal = Vector3::Up;
    // スティック入力中か連続射撃中だけ環軌道へ出る。
    bool IsOnOrbit = false;
};

bool LucianCharacter::IsDroneHoldGripActive() const
{
    return m_ActionController.GetActionState() == ActionState::DroneHold && m_Drone.IsInHand() && m_LeftHandNodeIndex >= 0;
}

Matrix LucianCharacter::GetDroneHoldSwayOffset(const Matrix& world) const
{
    return m_SecondaryMotion.GetDroneHoldSwayOffset(m_AnimationController, world, IsDroneHoldGripActive());
}

Matrix LucianCharacter::GetDroneHoldGripShakeOffset(const Matrix& hitWorld) const
{
    if (!IsDroneHoldGripActive()) return Matrix::Identity;

    // 軽い被弾で表示がずれても、子機と左手は一緒に動かす。
    return Matrix::CreateTranslation(hitWorld.Translation() - GetWorldPosition());
}

void LucianCharacter::UpdateWeapons(float deltaTime, const Vector3& podAimInput)
{
    // ----- 子機の向きの基準 -----
    const Transform transform = GetWorldTransform();
    // 回転攻撃の間も子機は回転につられず、回転の外側の向きを基準に付いてくる。
    const float followYaw = m_ActionController.GetFollowYaw();
    const AreaMovementSettings& movement = GetMovement().GetAreaMovementSettings();
    const bool is2D = movement.Mode != AreaMovementMode::Free3D;
    const Camera* camera = GetGameplayCamera();
    // 3D の子機の付く位置は、主角の向きではなくカメラの視線を基準にする（画面の左右・手前）。
    const Vector3 view = camera ? camera->GetTarget() - camera->GetPosition() : Vector3::Zero;
    float droneYaw = followYaw;
    if (view.x * view.x + view.z * view.z > 1.0e-6f)
    {
        droneYaw = std::atan2(-view.x, -view.z);
    }
    // ----- 照準の位置を決める -----
    std::optional<Vector3> aimPosition = GetLockOnTargetPosition();
    const bool isLockedOn = aimPosition.has_value();
    std::optional<Segment> aimRay;
    DroneOrbit2D orbit;
    if (is2D)
    {
        orbit = MakeDroneOrbit2D(view, movement, followYaw, podAimInput, aimPosition);
        // 非ロック時は射線を使わず、子機の現在位置からスティック方向の遠点を狙う。機首と弾がスティック方向と平行になる。
        if (!aimPosition)
        {
            aimPosition = m_Drone.GetWorldPosition() + orbit.Direction * m_Drone.GetAimRayDistance();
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
            CollisionSystem::GetInstance()->RaycastStage(ray, stageT);
            const float enemyT = FindDroneAimEnemyHitT(*this, *ObjectManager::GetInstance(), ray);
            return Vector3::Lerp(ray.StartPoint, ray.EndPoint, std::min(stageT, enemyT));
        };
        const Vector3 hitPosition = findHit(*aimRay);
        // 主役の正面（水平）へも射線を打ち、その命中点と画面中央の命中点を補間して切り替えの跳びを避ける。
        Vector3 origin = transform.GetPosition();
        origin.y = m_Drone.GetWorldPosition().y;
        const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(followYaw));
        const Vector3 forwardHit = findHit(Segment{origin, origin + forward * m_Drone.GetAimRayDistance()});
        aimPosition = Vector3::Lerp(forwardHit, hitPosition, m_DroneAimBlend);
    }
    // 光線を放った後は、相手が動いても撃った方向のまま構え続ける。
    if (!m_ActionController.IsDroneBeamAiming())
    {
        m_DroneBeamDirection.reset();
    }
    else if (m_DroneBeamDirection)
    {
        aimPosition = m_Drone.GetWorldPosition() + *m_DroneBeamDirection * m_Drone.GetAimRayDistance();
    }
    else if (!is2D && !isLockedOn)
    {
        // ロックしていなければ、カメラが上を向いていても、体の正面へ水平に撃つ。
        const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(followYaw));
        aimPosition = m_Drone.GetWorldPosition() + forward * m_Drone.GetAimRayDistance();
    }
    // ----- 子機を動かす -----
    if (m_ActionController.IsDroneBeamAiming() && m_LeftHandNodeIndex >= 0)
    {
        // 光線を撃つ間は、手を放す瞬間の左手の前に子機を置き続ける。体が回る間も反動で手が上がっても動かさない。
        if (!m_DroneBeamDirection)
        {
            const LucianActionPhaseSettings& release = m_ActionSettings.Find(GetActionState())->Phases[1];
            m_DroneBeamHandPosition = Vector3::Transform(m_AnimationController.SampleNodePosition(
                m_Model->GetSkeleton(), release.Animation, release.Playback.StartClipRatio, m_LeftHandNodeIndex), GetWorldMatrix());
        }
        m_Drone.UpdateGrab(m_DroneBeamHandPosition, m_ActionSettings.DroneBeamShot.HandOffset, followYaw, deltaTime,
            aimPosition ? &*aimPosition : nullptr);
    }
    else if (m_ActionController.GetActionState() == ActionState::DroneHold && m_LeftHandNodeIndex >= 0)
    {
        // 子機を掴むActionの間は、左手の現在位置へ飛び、届いたら手に付く。
        const Matrix handWorld = Transform::ComposeMatrix(m_AnimationController.GetNodeModelMatrix(m_LeftHandNodeIndex), GetWorldMatrix());
        m_Drone.UpdateGrab(handWorld.Translation(), m_Drone.GetHandOffset(), transform.GetRotation().y, deltaTime, aimPosition ? &*aimPosition : nullptr);
    }
    else if (orbit.IsOnOrbit && aimPosition)
    {
        m_Drone.Update2D(transform.GetPosition(), orbit.Direction, orbit.PlaneNormal, deltaTime, *aimPosition);
    }
    else
    {
        // 2D の待機中は 3D と同じ追従で、主役の向きを基準に後方へ付く。
        m_Drone.Update(transform.GetPosition(), GetMovement().GetVelocity(), is2D ? followYaw : droneYaw, deltaTime,
            aimPosition ? &*aimPosition : nullptr);
    }
    UpdateDroneBeam();
    // ----- カメラの支点と剣 -----
    UpdateDroneCameraPivot(droneYaw, is2D, isLockedOn, deltaTime);
    const Matrix characterWorld = m_ActionController.GetSpinAttackLeanWorld(transform.GetMatrix());
    m_PhantomSwords.Update(characterWorld, deltaTime, m_Sword);
    if (m_PhantomSwords.IsOriginalSwordHidden()) return;

    // 空中重攻撃は剣をほとんど振らず、落下で軌跡を引くため、その場に残す。
    const bool isTrailFollowingBody = m_ActionController.GetActionState() != ActionState::AirHeavyAttack;
    m_Sword.SetTrailSwing(m_AttackColliders.GetTrailStyleName(), isTrailFollowingBody);
    // Animator の現在姿勢を渡す。武器側はキャラクターや入力を読み取らない。
    m_Sword.Update(
        characterWorld,
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetHandNodeIndex()),
        m_AnimationController.GetNodeModelMatrix(m_Sword.GetBackNodeIndex()),
        IsCombatModeActive() && !m_ActionController.IsDroneBeamActive(),
        deltaTime);
}

// 手を放した瞬間に呼ぶ。撃つ方向をここで固定する。
bool LucianCharacter::FireDroneBeam()
{
    if (!m_DroneBeam) return false;

    m_DroneBeamDirection = m_Drone.AimMuzzle();
    if (!m_DroneBeamDirection) return false;

    m_DroneBeam->Fire(m_ActionSettings.DroneBeamShot);
    if (UpdateDroneBeamLine() && m_DroneBeamHitEffect)
    {
        m_DroneBeamHitEffect->SetDirection(-*m_DroneBeamDirection);
        m_DroneBeamHitEffect->EmitAt(m_DroneBeam->GetEndPoint());
    }
    return true;
}

// 引き絞りの光と光線を子機に合わせる。落下などで構えが解けたら光線も止める。
void LucianCharacter::UpdateDroneBeam()
{
    if (!m_DroneBeam) return;

    const std::optional<std::pair<float, float>> chargeSeconds = m_ActionController.GetDroneBeamChargeSeconds();
    if (chargeSeconds && !m_DroneBeamDirection)
    {
        m_DroneBeam->SetCharge(m_ActionSettings.DroneBeamShot, m_Drone.GetWorldPosition(), m_Drone.GetMuzzlePosition(),
            chargeSeconds->first, chargeSeconds->second);
        return;
    }
    m_DroneBeam->ClearCharge();
    if (!m_DroneBeam->IsFiring()) return;

    if (!m_DroneBeamDirection)
    {
        m_DroneBeam->Stop();
        return;
    }
    UpdateDroneBeamLine();
}

// 最初の壁で光線を止める。
bool LucianCharacter::UpdateDroneBeamLine()
{
    const Vector3 start = m_Drone.GetMuzzlePosition();
    const Vector3 farEnd = start + *m_DroneBeamDirection * m_ActionSettings.DroneBeamShot.Length;
    float hitT = 1.0f;
    const bool isBlocked = CollisionSystem::GetInstance()->RaycastStage({start, farEnd}, hitT) && hitT < 1.0f;
    m_DroneBeam->SetLine(start, isBlocked ? Vector3::Lerp(start, farEnd, hitT) : farEnd);
    return isBlocked;
}

std::optional<BoundingCapsule> LucianCharacter::GetDroneBeamCapsule() const
{
    if (!m_DroneBeam || !m_DroneBeam->IsFiring()) return std::nullopt;

    return BoundingCapsule{m_DroneBeam->GetStartPoint(), m_DroneBeam->GetEndPoint(), m_ActionSettings.DroneBeam.AttackHitboxRadius};
}

std::optional<SpecialCooldown> LucianCharacter::GetSpecialCooldown() const
{
    const float remainingSeconds = m_ActionController.GetDroneBeamCooldownRemainingSeconds();
    const float totalSeconds = m_ActionSettings.DroneBeam.CooldownSeconds;
    if (remainingSeconds <= 0.0f || totalSeconds <= 0.0f) return std::nullopt;

    return SpecialCooldown{m_Drone.GetWorldPosition(), remainingSeconds, std::min(remainingSeconds / totalSeconds, 1.0f)};
}

// 2D の区域で、子機が回る平面と環軌道上の向きを決める。aimPosition はロック中の敵の位置。
LucianCharacter::DroneOrbit2D LucianCharacter::MakeDroneOrbit2D(const Vector3& view, const AreaMovementSettings& movement,
    float followYaw, const Vector3& podAimInput, const std::optional<Vector3>& aimPosition) const
{
    bool isOnOrbit2D = false;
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
    if (movement.Mode == AreaMovementMode::SideAxis || movement.Mode == AreaMovementMode::Rail)
    {
        planeRight = (movement.Mode == AreaMovementMode::Rail) ? movement.RailAxis : movement.MoveAxis;
        if (!movement.RailPathPoints.empty())
        {
            // 経路は曲がるので、いまいる区間の向きを使う。
            planeRight = GetMovement().GetRailPathDirection(GetWorldPosition(), 1.0f);
        }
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
    const Vector3 planeNormal = planeRight.Cross(planeUp);
    const Vector3 center = m_Drone.GetOrbitCenter2D(GetWorldPosition());
    Vector3 orbitDirection = Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(followYaw));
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
    return {orbitDirection, planeNormal, isOnOrbit2D};
}

void LucianCharacter::UpdateDroneCameraPivot(float droneYaw, bool is2D, bool isLockedOn, float deltaTime)
{
    // 3D で子機を手放して上を向いている間だけ、支点を子機の追従位置へ寄せる。寄せ方は LucianCameraOffsets が持つ。
    const bool isCameraAimingUp = m_Drone.IsAimCameraFollowEnabled() && !is2D && !isLockedOn && !m_Drone.IsInHand();
    const Vector3& position = GetWorldPosition();
    m_CameraOffsets.UpdateDronePivot(m_Drone.GetCurrentFollowPosition(position, droneYaw) - position,
        isCameraAimingUp ? m_DroneAimBlend : 0.0f, m_Drone.GetAimCameraFollowSpeed(), deltaTime);
}
