#pragma once

#include <optional>
#include <string>

#include "Graphics/Material/MaterialData.h"
#include "Graphics/Import/TextureSource.h"
#include "Graphics/Model/Vertex3D.h"
#include <assimp/vector3.h>

struct aiMesh;
struct aiMaterial;
struct aiScene;

namespace AssimpConverter
{
aiVector3D BuildFallbackTangent(const aiVector3D& normal);
MaterialData ToMaterial(const aiMaterial& material);
std::string ResolveTexturePath(const std::string& importedPath, const std::string& textureDirectory);
// 内蔵画像をコピーし、外部画像は解決したパスを保持する。GPU リソースは作成しない。
std::optional<TextureSource> ToTextureSource(
    const aiScene& scene,
    const std::string& importedPath,
    const std::string& textureDirectory,
    std::string& error);
// vertexIndex は呼び出し元で mNumVertices 未満に制限する。
Vertex3D ToVertex(const aiMesh& mesh, unsigned int vertexIndex);
}
