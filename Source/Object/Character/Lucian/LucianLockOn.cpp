#include "Object/Character/Lucian/LucianLockOn.h"

#include <cmath>
#include <limits>
#include <memory>

#include "Camera/Camera.h"
#include "Collision/CollisionSystem.h"
#include "Graphics/Device/Renderer.h"
#include "Object/Character/CharacterBase.h"
#include "Object/Character/EnemyManager.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kSwitchMinDirectionDot = 0.70710678f; // cos(45°)
    constexpr float kSwitchAnglePenalty = 2.0f;
    // 鎖定できる視野。画面端 (NDC ±1) の外側にこれだけ余白を足す。1.25 で上下左右に画面半分の 1/4 ずつ広い。
    constexpr float kViewMarginNdc = 1.25f;
    // 鎖定中の敵が上の視野の外か、カメラから壁越しになってから解除するまでの秒数。
    constexpr float kHiddenReleaseSeconds = 3.0f;

    float GetAspectRatio()
    {
        if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
        {
            const UINT width = renderer->GetWidth();
            const UINT height = renderer->GetHeight();
            if (width > 0 && height > 0)
            {
                return static_cast<float>(width) / static_cast<float>(height);
            }
        }
        return 1.0f;
    }

    std::optional<Vector2> ProjectToNdc(const Vector3& position, const Matrix& viewProjection)
    {
        const Vector4 clip = Vector4::Transform(Vector4(position.x, position.y, position.z, 1.0f), viewProjection);
        if (clip.w <= 0.0f || !std::isfinite(clip.w)) return std::nullopt;

        const Vector2 ndc{clip.x / clip.w, clip.y / clip.w};
        if (!std::isfinite(ndc.x) || !std::isfinite(ndc.y)) return std::nullopt;

        return ndc;
    }

    // 有効な Hurt 判定の中心を照準にし、無ければ移動用カプセルの中心を使う。
    Vector3 GetLockOnPosition(const CharacterBase& targetCharacter)
    {
        for (const Collider& collider : targetCharacter.GetColliders())
        {
            if (collider.IsEnabled && collider.type == ColliderType::Hurtbox)
            {
                return collider.GetCenter();
            }
        }
        const BoundingCapsule& capsule = targetCharacter.GetMovement().GetCapsule();
        return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    }

    bool IsStageBetween(const Vector3& from, const Vector3& to)
    {
        float hitT = 1.0f;
        return CollisionSystem::GetInstance()->RaycastStage({from, to}, hitT) && hitT < 1.0f;
    }
}

LucianLockOn::LucianLockOn(const CharacterBase& character, const EnemyManager& enemies)
    : m_Character(character), m_Enemies(enemies)
{
}

bool LucianLockOn::Update(const Camera* camera, float deltaTime)
{
    if (m_TargetId == 0) return false;

    if (const std::optional<Vector3> position = GetTargetPosition())
    {
        // 取得と同じ視野で見えない間だけ数え、続けて見えなければ解除する。
        const std::optional<Vector2> ndc = camera
            ? ProjectToNdc(*position, camera->GetViewMatrix() * camera->GetProjectionMatrix(GetAspectRatio()))
            : std::nullopt;
        const bool isSeen = ndc.has_value() && std::abs(ndc->x) <= kViewMarginNdc && std::abs(ndc->y) <= kViewMarginNdc &&
            !IsStageBetween(camera->GetPosition(), *position);
        m_HiddenSeconds = isSeen ? 0.0f : m_HiddenSeconds + deltaTime;
        if (m_HiddenSeconds < kHiddenReleaseSeconds) return false;

        Clear();
        return true;
    }

    const CharacterBase* target = dynamic_cast<const CharacterBase*>(ObjectManager::GetInstance()->FindObject(m_TargetId));
    if (!target || !target->IsAlive())
    {
        // 死亡・削除時は通常の取得条件で次の敵を探す。自動で移るので、壁の向こうの敵は除く。
        m_TargetId = SelectTarget(camera, std::nullopt, GetLockOnPosition(m_Character));
        m_HiddenSeconds = 0.0f;
    }
    else
    {
        // 距離超過などでは従来どおり解除する。
        Clear();
    }
    return true;
}

bool LucianLockOn::Toggle(const Camera* camera)
{
    if (m_TargetId != 0)
    {
        Clear();
        return true;
    }
    m_TargetId = SelectTarget(camera);
    return m_TargetId != 0;
}

bool LucianLockOn::ChangeTarget(const Vector2& switchDirection, const Camera* camera)
{
    const std::uint64_t targetId = SelectTarget(camera, switchDirection);
    if (targetId == 0 || targetId == m_TargetId) return false;

    m_TargetId = targetId;
    m_HiddenSeconds = 0.0f;
    return true;
}

bool LucianLockOn::ChangeTargetInOrder(bool isReversed, const Camera* camera)
{
    // 方向の側に一体でもいればそこから選ぶ。NDC は上が正。
    constexpr float kSameSideDot = 0.0f;
    const float sign = isReversed ? -1.0f : 1.0f;
    for (const Vector2& direction : {Vector2(sign, 0.0f), Vector2(0.0f, -sign)})
    {
        const std::uint64_t targetId = SelectTarget(camera, direction, std::nullopt, kSameSideDot);
        if (targetId == 0 || targetId == m_TargetId) continue;

        m_TargetId = targetId;
        m_HiddenSeconds = 0.0f;
        return true;
    }
    return false;
}

void LucianLockOn::SwitchTarget(const CharacterBase& target)
{
    if (m_TargetId == 0 || !IsCandidate(target, m_Settings.ReleaseDistance)) return;

    m_TargetId = target.GetId();
    m_HiddenSeconds = 0.0f;
}

// 移動モードを問わず、範囲内の生存している敵だけを候補にする。
bool LucianLockOn::IsCandidate(const CharacterBase& targetCharacter, float maxDistance) const
{
    if (!m_Character.IsAlive()) return false;
    if (!targetCharacter.IsAlive()) return false;
    if (!m_Character.IsEnemyOf(targetCharacter)) return false;

    const float playerDistance = Vector3::Distance(m_Character.GetWorldPosition(), targetCharacter.GetWorldPosition());
    return playerDistance <= maxDistance;
}

std::optional<Vector3> LucianLockOn::GetTargetPosition() const
{
    const CharacterBase* targetCharacter = dynamic_cast<const CharacterBase*>(ObjectManager::GetInstance()->FindObject(m_TargetId));
    if (!targetCharacter || !IsCandidate(*targetCharacter, m_Settings.ReleaseDistance)) return std::nullopt;

    return GetLockOnPosition(*targetCharacter);
}

std::optional<Vector3> LucianLockOn::GetCandidatePosition(const Camera* camera) const
{
    const std::uint64_t candidateId = SelectTarget(camera);
    const CharacterBase* candidate = dynamic_cast<const CharacterBase*>(ObjectManager::GetInstance()->FindObject(candidateId));
    if (!candidate || !IsCandidate(*candidate, m_Settings.AcquireDistance)) return std::nullopt;

    return GetLockOnPosition(*candidate);
}

std::uint64_t LucianLockOn::SelectTarget(const Camera* gameplayCamera, const std::optional<Vector2>& switchDirection, const std::optional<Vector3>& sightOrigin,
    float minDirectionDot) const
{
    if (!gameplayCamera) return 0;

    const float aspectRatio = GetAspectRatio();
    const Camera& camera = *gameplayCamera;
    const Matrix viewProjection = camera.GetViewMatrix() * camera.GetProjectionMatrix(aspectRatio);
    const bool isSwitching = switchDirection.has_value();
    Vector2 origin = Vector2::Zero;
    if (isSwitching)
    {
        const std::optional<Vector3> currentPosition = GetTargetPosition();
        if (!currentPosition.has_value()) return 0;

        // 現在の対象がカメラの後ろに回ったときは画面中央を基準にする。
        origin = ProjectToNdc(*currentPosition, viewProjection).value_or(Vector2::Zero);
    }

    std::uint64_t bestTargetId = 0;
    std::uint64_t bestOnScreenId = 0;
    float bestOnScreenDistanceSquared = std::numeric_limits<float>::infinity();
    float bestCameraDistance = std::numeric_limits<float>::infinity();
    bool bestIsOffScreen = false;
    float bestSwitchScore = std::numeric_limits<float>::infinity();
    std::uint64_t bestFallbackId = 0;
    float bestFallbackScore = std::numeric_limits<float>::infinity();
    for (const EnemyManager::Entry& entry : m_Enemies.GetEntries())
    {
        const CharacterBase* enemy = entry.Enemy.get();
        if (enemy->IsDestroyRequested() || (isSwitching && enemy->GetId() == m_TargetId))
        {
            continue;
        }
        const float maxDistance = (enemy->GetId() == m_TargetId) ? m_Settings.ReleaseDistance : m_Settings.AcquireDistance;
        if (!IsCandidate(*enemy, maxDistance))
        {
            continue;
        }
        const Vector3 position = GetLockOnPosition(*enemy);
        // 画面より少し広い視野の外の敵と、カメラから壁越しになる敵は、取得・切替・予告のどれでも候補にしない。
        const std::optional<Vector2> ndc = ProjectToNdc(position, viewProjection);
        if (!ndc.has_value() || std::abs(ndc->x) > kViewMarginNdc || std::abs(ndc->y) > kViewMarginNdc) continue;
        if (IsStageBetween(camera.GetPosition(), position)) continue;
        if (sightOrigin.has_value() && IsStageBetween(*sightOrigin, position)) continue;
        if (isSwitching)
        {
            Vector2 offset = *ndc - origin;
            // 画面上の距離と角度を求めるため、横方向をビューポートの縦横比で補正する。
            offset.x *= aspectRatio;
            const float distance = offset.Length();
            if (distance <= 0.0f) continue;

            const float directionDot = (offset / distance).Dot(*switchDirection);
            if (directionDot < minDirectionDot) continue;

            const float score = distance * (1.0f + (1.0f - directionDot) * kSwitchAnglePenalty);
            if (directionDot >= kSwitchMinDirectionDot && score < bestSwitchScore)
            {
                bestSwitchScore = score;
                bestTargetId = enemy->GetId();
            }
            if (score < bestFallbackScore)
            {
                bestFallbackScore = score;
                bestFallbackId = enemy->GetId();
            }
            continue;
        }

        // 画面内の敵を余白の敵より優先し、その中で、切替と同じく横を縦横比で補正した見た目の距離で画面中央に近い敵を選ぶ。
        const bool isOffScreen = std::abs(ndc->x) > 1.0f || std::abs(ndc->y) > 1.0f;
        const float cameraDistance = Vector3::Distance(position, camera.GetPosition());
        const float distanceSquared = Vector2(ndc->x * aspectRatio, ndc->y).LengthSquared();
        if (bestOnScreenId == 0 || (!isOffScreen && bestIsOffScreen) ||
            (isOffScreen == bestIsOffScreen && (distanceSquared < bestOnScreenDistanceSquared ||
                (distanceSquared == bestOnScreenDistanceSquared && cameraDistance < bestCameraDistance))))
        {
            bestIsOffScreen = isOffScreen;
            bestOnScreenDistanceSquared = distanceSquared;
            bestCameraDistance = cameraDistance;
            bestOnScreenId = enemy->GetId();
        }
    }

    if (bestOnScreenId != 0) return bestOnScreenId;

    if (isSwitching && bestTargetId == 0) return bestFallbackId;

    return bestTargetId;
}

