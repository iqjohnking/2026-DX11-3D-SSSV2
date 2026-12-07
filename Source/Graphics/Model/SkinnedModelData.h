#pragma once

#include "Graphics/Model/ModelData.h"
#include "Graphics/Animation/Skeleton.h"
#include "Graphics/Model/SkinnedVertex3D.h"

/// スキニング頂点とインデックス、対応する材質を持つメッシュ。
struct SkinnedMeshData
{
    std::string Name;
    unsigned int MaterialIndex = 0;
    std::vector<SkinnedVertex3D> Vertices;
    std::vector<unsigned int> Indices;
};

/// Importer の破棄後も使用できる CPU データ。再生中の姿勢は保持しない。
struct SkinnedModelData
{
    Skeleton SkeletonData;
    std::vector<SkinnedMeshData> Meshes;
    std::vector<ModelMaterialData> Materials;
    std::vector<std::string> Warnings;
};
