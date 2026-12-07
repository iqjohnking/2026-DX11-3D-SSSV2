#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Graphics/Material/MaterialData.h"
#include "Graphics/Import/TextureSource.h"
#include "Graphics/Model/ModelData.h"
#include "Graphics/Model/Vertex3D.h"
#include <assimp/vector3.h>

struct aiMesh;
struct aiMaterial;
struct aiScene;

/// Assimp のデータを描画で使う頂点、材質、画像の参照へ変換する。
namespace AssimpConverter
{
aiVector3D BuildFallbackTangent(const aiVector3D& normal);
MaterialData ToMaterial(const aiMaterial& material);
std::string ResolveTexturePath(const std::string& importedPath, const std::string& textureDirectory);
/// 内蔵画像をコピーし、外部画像は解決したパスを保持する。GPU リソースは作成しない。
std::optional<TextureSource> ToTextureSource(
    const aiScene& scene,
    const std::string& importedPath,
    const std::string& textureDirectory,
    std::string& error);
/// 名前・材質値・diffuse の先頭の画像をまとめて作る。画像の失敗は outWarnings に足し、材質自体は返す。
ModelMaterialData ToMaterialData(
    const aiScene& scene,
    const aiMaterial& material,
    const std::string& textureDirectory,
    std::vector<std::string>& outWarnings);
/// vertexIndex は呼び出し元で mNumVertices 未満に制限する。
Vertex3D ToVertex(const aiMesh& mesh, unsigned int vertexIndex);
}
