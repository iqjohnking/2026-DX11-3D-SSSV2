#pragma once

#include "Graphics/Model/ModelData.h"
#include "Graphics/Animation/Skeleton.h"
#include "Graphics/Model/SkinnedVertex3D.h"

/// モーフが一つの頂点へ加えるずれ。骨で動かす前の座標で持つ。
struct MorphVertexDelta
{
    unsigned int VertexIndex = 0;
    DirectX::SimpleMath::Vector3 Position;
    DirectX::SimpleMath::Vector3 Normal;
};

/// 表情など、元の形からの変形一つ。元の形と違う頂点だけを持つ。
struct MorphTargetData
{
    std::string Name;
    std::vector<MorphVertexDelta> Vertices;
};

/// スキニング頂点とインデックス、対応する材質を持つメッシュ。
struct SkinnedMeshData
{
    std::string Name;
    unsigned int MaterialIndex = 0;
    std::vector<SkinnedVertex3D> Vertices;
    std::vector<unsigned int> Indices;
    // 材質で分かれた同じメッシュは、同じ並びのモーフを持つ。
    std::vector<MorphTargetData> MorphTargets;
};

/// Importer の破棄後も使用できる CPU データ。再生中の姿勢は保持しない。
struct SkinnedModelData
{
    Skeleton SkeletonData;
    std::vector<SkinnedMeshData> Meshes;
    std::vector<ModelMaterialData> Materials;
    std::vector<std::string> Warnings;
};
