#pragma once

#include <span>
#include "Collision/Collider.h"

class ObjectBase;
class ObjectManager;

/// カメラが物体の Collider へ視線を通す問い合わせ。どの Collider をカメラの対象にするかもここで決める。
/// CollisionSystem には依存せず、共通の線分判定（IntersectSegment）だけを使う。
namespace CameraCollisionQuery
{
    /// カメラ避障用。避障が有効な物体の Collider を調べ、最も近い交点の割合を返す。
    bool RaycastCameraBlock(const ObjectManager& objects, const Segment& segment, float& outHitT, const ObjectBase* ignored);
    /// 物体の Collider がいずれかの視線と交差するか。遮蔽を使う物体だけから呼ぶ。
    bool IsCameraOccluding(const ObjectBase& object, std::span<const Segment> segments);
}
