#pragma once

#include "CollisionGeometry.h"

enum class ColliderType
{
	None,
	Segment,
	Plane,
	Sphere,
	Capsule,
	Cylinder,
	AABB,
	OBB,
	Ramp,
	Quad
};

enum class ColliderKind
{
	Body,   // 物理的な当たり判定用
	Hurt,   // ダメージを受ける判定用
	Attack, // 攻撃判定用
	Stage,  // ステージの当たり判定用
	Sensor  // センサー判定用
};

struct Collider
{
	ColliderType type = ColliderType::None;
	ColliderKind kind = ColliderKind::Body;
	bool Enabled = true;

	Segment segment{};
	CollisionPlane plane{};
	float planeSize = 10.0f;
	CollisionBoundingSphere sphere{};
	BoundingCapsule capsule{};
	BoundingCylinder cylinder{};
	BoundingBoxAABB aabb{};
	BoundingBoxOBB obb{};
	RampCollider ramp{};
	QuadCollider quad{};
};

bool CheckCollision(const Collider& a, const Collider& b);

// 未対応の組み合わせと、実際の非衝突を区別する。
bool IsCollisionSupported(ColliderType first, ColliderType second);
