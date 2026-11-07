#include "Object/Character/Lucian/LucianLockOn.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

#include "Camera/Camera.h"
#include "Object/Character/CharacterBase.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 有効な Hurt 判定の中心を照準にし、無ければ移動用カプセルの中心を使う。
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
}

LucianLockOn::LucianLockOn(const CharacterBase& character, const ObjectManager& objects)
    : m_Character(character), m_Objects(objects)
{
}

bool LucianLockOn::Update(const Camera* camera)
{
    if (m_TargetId == 0 || GetTargetPosition().has_value()) return false;

    const CharacterBase* target = dynamic_cast<const CharacterBase*>(m_Objects.FindObject(m_TargetId));
    if (!target || !target->IsAlive() || target->IsDestroyRequested())
    {
        // 死亡・削除時は通常の取得条件で次の敵を探す。
        m_TargetId = SelectTarget(0, camera);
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
    m_TargetId = SelectTarget(0, camera);
    return m_TargetId != 0;
}

bool LucianLockOn::ChangeTarget(bool isNext, const Camera* camera)
{
    if (!GetTargetPosition().has_value()) return false;

    const std::uint64_t targetId = SelectTarget(isNext ? 1 : -1, camera);
    if (targetId == 0 || targetId == m_TargetId) return false;

    m_TargetId = targetId;
    return true;
}

// 操作可能な移動モードで、範囲内の生存している敵だけを候補にする。
bool LucianLockOn::IsCandidate(const CharacterBase& targetCharacter, float maxDistance) const
{
    if (!m_Character.IsAlive()) return false;

    const AreaMovementMode mode = m_Character.GetMovement().GetAreaMovementSettings().Mode;
    if (mode != AreaMovementMode::Free3D && mode != AreaMovementMode::SideAxis && mode != AreaMovementMode::TopDown2D) return false;
    if (!targetCharacter.IsAlive() || targetCharacter.IsDestroyRequested()) return false;
    if (!m_Character.IsEnemyOf(targetCharacter)) return false;

    const float playerDistance = Vector3::Distance(m_Character.GetTransform().GetPosition(), targetCharacter.GetTransform().GetPosition());
    return playerDistance <= maxDistance;
}

std::optional<Vector3> LucianLockOn::GetTargetPosition() const
{
    const CharacterBase* targetCharacter = dynamic_cast<const CharacterBase*>(m_Objects.FindObject(m_TargetId));
    if (!targetCharacter || !IsCandidate(*targetCharacter, m_Settings.ReleaseDistance)) return std::nullopt;

    return GetLockOnPosition(*targetCharacter);
}

std::optional<Vector3> LucianLockOn::GetCandidatePosition(const Camera* camera) const
{
    const std::uint64_t candidateId = SelectTarget(0, camera);
    const CharacterBase* candidate = dynamic_cast<const CharacterBase*>(m_Objects.FindObject(candidateId));
    if (!candidate || !IsCandidate(*candidate, m_Settings.AcquireDistance)) return std::nullopt;

    return GetLockOnPosition(*candidate);
}

std::uint64_t LucianLockOn::SelectTarget(int switchDirection, const Camera* gameplayCamera) const
{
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
        float CameraDistance;
    };

    // ワールド内のオブジェクトからキャラクターを探し、敵と距離の条件で絞る。
    std::vector<Candidate> candidates;
    for (const std::shared_ptr<ObjectBase>& object : m_Objects.GetObjects())
    {
        const CharacterBase* enemy = dynamic_cast<const CharacterBase*>(object.get());
        if (!enemy)
        {
            continue;
        }
        // 現在の対象には解除距離、それ以外には新規取得距離を使う。
        const float maxDistance = (enemy->GetId() == m_TargetId) ?
            m_Settings.ReleaseDistance : m_Settings.AcquireDistance;
        if (!IsCandidate(*enemy, maxDistance))
        {
            continue;
        }
        Vector3 direction = GetLockOnPosition(*enemy) - camera.GetPosition();
        const float cameraDistance = direction.Length();
        if (cameraDistance < 1.0e-6f)
        {
            continue;
        }
        direction /= cameraDistance;
        // カメラ前方の候補を残す。画面内かどうかや障害物は判定しない。
        // 内積が 1 に近いほどカメラ中央の方向に近い。
        const float centerScore = direction.Dot(forward);
        if (centerScore <= 0.0f)
        {
            continue;
        }
        const float horizontalAngle = std::atan2(direction.Dot(right), centerScore);
        candidates.push_back({enemy->GetId(), centerScore, horizontalAngle, cameraDistance});
    }

    if (candidates.empty()) return 0;

    if (switchDirection == 0)
    {
        // 画面中央に近い敵を優先し、同じ方向なら近い敵を選ぶ。
        const std::vector<Candidate>::iterator best = std::max_element(candidates.begin(), candidates.end(),
            [](const Candidate& leftCandidate, const Candidate& rightCandidate)
            {
                if (leftCandidate.CenterScore != rightCandidate.CenterScore)
                {
                    return leftCandidate.CenterScore < rightCandidate.CenterScore;
                }
                return leftCandidate.CameraDistance > rightCandidate.CameraDistance;
            });
        return best->Id;
    }
    // 左右の角度順に並べ、端では反対側へ循環する。
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& leftCandidate, const Candidate& rightCandidate)
    {
        if (leftCandidate.HorizontalAngle != rightCandidate.HorizontalAngle)
        {
            return leftCandidate.HorizontalAngle < rightCandidate.HorizontalAngle;
        }
        return leftCandidate.Id < rightCandidate.Id;
    });

    const std::vector<Candidate>::iterator currentCandidate = std::find_if(candidates.begin(), candidates.end(),
        [this](const Candidate& candidate) { return candidate.Id == m_TargetId; });
    if (currentCandidate == candidates.end())
    {
        return SelectTarget(0, gameplayCamera);
    }
    const std::size_t currentIndex = static_cast<std::size_t>(currentCandidate - candidates.begin());
    const std::size_t candidateCount = candidates.size();
    const std::size_t nextIndex = (currentIndex + 1) % candidateCount;
    const std::size_t previousIndex = (currentIndex + candidateCount - 1) % candidateCount;
    return (switchDirection > 0) ? candidates[nextIndex].Id : candidates[previousIndex].Id;
}

