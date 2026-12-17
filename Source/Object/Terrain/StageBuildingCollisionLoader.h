#pragma once

#include <string>
#include <vector>
#include "Collision/CollisionGeometry.h"

/// 建物の衝突形状 1 つ分（モデル座標）。
struct StageBuildingCollisionShape
{
    enum class Kind { Box, Ramp, Frustum };
    Kind Type = Kind::Box;
    /// 回転前の箱の最小座標と最大座標。
    BoundingBoxAABB Bounds{};
    /// 鉛直軸まわりの回転（ラジアン）。箱は中心、斜面は Position を軸にする。
    float Yaw = 0.0f;
    /// 斜面：StageRamp と同じ定義。Position は底面の中心。
    Vector3 Position{};
    float Width = 0.0f;
    float Height = 0.0f;
    float BottomLength = 0.0f;
    float TopWidth = 0.0f;
    float TopLength = 0.0f;
    float TopPosition = 1.0f;
};

/// 建物番号に対応する箱・斜面の一覧を読み込む。形状はモデル座標で返す。
namespace StageBuildingCollisionLoader
{
    bool Load(int modelIndex, std::vector<StageBuildingCollisionShape>& outShapes, std::string& error);
}
