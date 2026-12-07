#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Graphics/Material/MaterialData.h"
#include "Graphics/Import/TextureSource.h"
#include "Graphics/Model/Vertex3D.h"

/// メッシュ名と材質番号はメッシュ単位で保持し、各頂点には重複して格納しない。
struct ModelMeshData
{
    std::string Name;
    unsigned int MaterialIndex = 0;
    std::vector<Vertex3D> Vertices;
    std::vector<unsigned int> Indices; // このメッシュ内の頂点番号。三角形のみを保持する。
};

/// モデルのインポート結果が持つ材質と画像の参照。GPU 資源はモデル作成時に用意する。
struct ModelMaterialData
{
    std::string Name;
    MaterialData Parameters{};
    std::optional<TextureSource> DiffuseTexture;
};

/// 一回のインポート結果。Assimp のシーンや Renderer の寿命には依存しない。
struct ModelData
{
    std::vector<ModelMeshData> Meshes;
    std::vector<ModelMaterialData> Materials;
    std::vector<std::string> Warnings; // 画像参照の不備や、除外した点・線などの診断。
};
