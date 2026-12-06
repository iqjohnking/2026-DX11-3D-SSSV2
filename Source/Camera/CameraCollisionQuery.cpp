#include "Camera/CameraCollisionQuery.h"

#include "Camera/CameraInteractionState.h"
#include "Object/ObjectManager.h"

namespace
{
    bool IsCameraCollider(const Collider& collider)
    {
        if (!collider.IsEnabled || collider.IsTrigger()) return false;
        return collider.type == ColliderType::Stage || collider.type == ColliderType::Body || collider.IsCameraShape;
    }
}

bool CameraCollisionQuery::RaycastCameraBlock(const ObjectManager& objects, const Segment& segment, float& outHitT, const ObjectBase* ignored)
{
    bool isFound = false;
    outHitT = 1.0f;
    for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
    {
        if (!object->IsActive() || object.get() == ignored)
        {
            continue;
        }
        // カメラと関わらない物体は状態を持たない。持っていても避障が無効なら対象外。
        const CameraInteractionState* camera = object->GetCameraInteractionState();
        if (!camera || !camera->GetSettings().IsCollisionEnabled)
        {
            continue;
        }
        for (const Collider& collider : object->GetColliders())
        {
            if (!IsCameraCollider(collider))
            {
                continue;
            }
            float hitT = 1.0f;
            if (!IntersectSegment(segment, collider, hitT))
            {
                continue;
            }
            // 敵や弾は動いて視線の起点を内側に含むことがある。その場合は遮りとして扱わず、
            // 腕が支点まで縮むのを防ぐ。地形は起点が内側に入らないため従来どおり扱う。
            if (collider.type != ColliderType::Stage && hitT <= 0.0f)
            {
                continue;
            }
            if (!isFound || hitT < outHitT)
            {
                outHitT = hitT;
                isFound = true;
            }
        }
    }
    return isFound;
}

bool CameraCollisionQuery::IsCameraOccluding(const ObjectBase& object, std::span<const Segment> segments)
{
    for (const Collider& collider : object.GetColliders())
    {
        if (!IsCameraCollider(collider))
        {
            continue;
        }
        for (const Segment& segment : segments)
        {
            float hitT = 1.0f;
            if (IntersectSegment(segment, collider, hitT)) return true;
        }
    }
    return false;
}
