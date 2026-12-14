/// @file
/// @brief 描画メッシュと同じ三角形で高さと法線を引くための高度場。

#pragma once

#include <memory>
#include <vector>
#include "Collision/CollisionGeometry.h"

/// 高度図の格子。ローカル座標で原点を中心に X/Z の Width×Depth を覆う。
/// 各マスは (x0,z0)-(x1,z1) の対角線で二つの三角形に分け、描画メッシュと同じ面を返す。
struct HeightfieldGrid
{
    int CountX = 0; // X 方向の頂点数（2 以上）
    int CountZ = 0;
    float Width = 0.0f;
    float Depth = 0.0f;
#if defined(_DEBUG)
    float HeightLimit = 0.0f; // 高度図の値を 0 からこの高さまでに収める。
#endif
    // 添字は z * CountX + x。z = 0 が -Z 側、x = 0 が -X 側。
    std::vector<float> Heights;

    float GetCellX() const { return Width / static_cast<float>(CountX - 1); }
    float GetCellZ() const { return Depth / static_cast<float>(CountZ - 1); }
    Vector3 GetPoint(int x, int z) const;
    /// ローカル X/Z の面の高さと法線。格子が 2×2 未満か、端の許容差を含めた範囲外なら false。
    bool Sample(float x, float z, float& outHeight, Vector3& outNormal) const;
};

/// 格子は共有し、Collider の写しでは Transform だけを複製する。
struct HeightfieldCollider
{
    std::shared_ptr<const HeightfieldGrid> Grid;
    Matrix World = Matrix::Identity;
    Matrix InverseWorld = Matrix::Identity;
    bool operator==(const HeightfieldCollider&) const = default;
};

// ワールド X/Z の真上・真下にある面の高さと法線。範囲外なら false。
bool FindHeightfieldSurface(const HeightfieldCollider& field, const Vector3& worldPosition, float& outHeight, Vector3& outNormal);
bool CollisionSegmentHeightfield(const Segment& segment, const HeightfieldCollider& field, float* hitT = nullptr);
bool IsCollisionSphereHeightfield(const CollisionBoundingSphere& sphere, const HeightfieldCollider& field);
bool IsCollisionCapsuleHeightfield(const BoundingCapsule& capsule, const HeightfieldCollider& field);
