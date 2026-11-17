#include "Graphics/Import/AssimpModelLoader.h"

#include <filesystem>
#include <utility>

#include "Graphics/Import/AssimpConverter.h"
#if defined(_DEBUG)
#include "Tools/Debug/AssimpSceneReport.h"
#endif

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

namespace AssimpModelLoader
{
std::optional<ModelData> Load(const std::string& filename, std::string& error, const ImportOptions& options)
{
    error.clear();
    Assimp::Importer importer;
    // 法線がないモデルでは Assimp に生成させ、変換処理の仮の法線に頼らない。
    unsigned int flags = aiProcess_ConvertToLeftHanded | aiProcess_Triangulate |
                         aiProcess_GenSmoothNormals | aiProcess_CalcTangentSpace;
    if (options.IsNodeTransformBakingEnabled)
    {
        flags |= aiProcess_PreTransformVertices;
    }

    const aiScene* scene = importer.ReadFile(filename, flags);
    if (scene == nullptr)
    {
        error = "Model import failed: " + filename + " — " + importer.GetErrorString();
        return std::nullopt;
    }
    if (!scene->HasMeshes())
    {
        error = "Model has no meshes: " + filename;
        return std::nullopt;
    }

    std::string textureDirectory = options.TextureDirectory;
    if (textureDirectory.empty())
    {
        const std::filesystem::path path = std::filesystem::path(std::u8string(filename.begin(), filename.end()));
        const std::u8string directory = path.parent_path().u8string();
        textureDirectory.assign(directory.begin(), directory.end());
        if (textureDirectory.empty())
        {
            textureDirectory = ".";
        }
    }

    ModelData result;
    result.Materials.reserve(scene->mNumMaterials);
    for (unsigned int i = 0; i < scene->mNumMaterials; ++i)
    {
        const aiMaterial& material = *scene->mMaterials[i];
        ModelMaterialData data;
        data.Name = material.GetName().C_Str();
        data.Parameters = AssimpConverter::ToMaterial(material);
        // 第一版は diffuse の先頭スロットだけを使用する。失敗しても別のスロットへ切り替えない。
        if (material.GetTextureCount(aiTextureType_DIFFUSE) > 0)
        {
            aiString path;
            if (material.GetTexture(aiTextureType_DIFFUSE, 0, &path) == AI_SUCCESS)
            {
                std::string textureError;
                data.DiffuseTexture = AssimpConverter::ToTextureSource(
                    *scene,
                    path.C_Str(),
                    textureDirectory,
                    textureError);
                if (!data.DiffuseTexture)
                {
                    result.Warnings.push_back("Material " + data.Name + ": " + textureError);
                }
            }
            else
            {
                result.Warnings.push_back("Material " + data.Name + ": diffuse texture reference is invalid.");
            }
        }
        result.Materials.push_back(std::move(data));
    }

    result.Meshes.reserve(scene->mNumMeshes);
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i)
    {
        const aiMesh& mesh = *scene->mMeshes[i];
        ModelMeshData data;
        data.Name = mesh.mName.C_Str();
        data.MaterialIndex = mesh.mMaterialIndex;
        if (!mesh.HasPositions())
        {
            result.Warnings.push_back("Mesh " + data.Name + ": no positions; skipped.");
            continue;
        }
        unsigned int skippedFaces = 0;
        for (unsigned int j = 0; j < mesh.mNumFaces; ++j)
        {
            const aiFace& face = mesh.mFaces[j];
            if (face.mNumIndices != 3)
            {
                ++skippedFaces;
                continue;
            }
            for (unsigned int k = 0; k < 3; ++k)
            {
                if (face.mIndices[k] >= mesh.mNumVertices)
                {
                    error = "Mesh " + data.Name + ": vertex index is out of range.";
                    return std::nullopt;
                }
                data.Indices.push_back(face.mIndices[k]);
            }
        }
        if (skippedFaces > 0)
        {
            result.Warnings.push_back("Mesh " + data.Name + ": skipped " +
                                      std::to_string(skippedFaces) + " non-triangle faces.");
        }
        if (data.Indices.empty())
        {
            continue;
        }
        if (data.MaterialIndex >= result.Materials.size())
        {
            error = "Mesh " + data.Name + ": material index is out of range.";
            return std::nullopt;
        }
        data.Vertices.reserve(mesh.mNumVertices);
        for (unsigned int j = 0; j < mesh.mNumVertices; ++j)
        {
            data.Vertices.push_back(AssimpConverter::ToVertex(mesh, j));
        }
        result.Meshes.push_back(std::move(data));
    }
    if (result.Meshes.empty())
    {
        error = "Model has no usable triangles: " + filename;
        return std::nullopt;
    }
#if defined(_DEBUG)
    if (options.IsReportWritingEnabled && !AssimpSceneReport::Write(scene, filename, flags))
    {
        result.Warnings.push_back("Failed to write model diagnostic report: " + filename);
    }
#endif
    return result;
}
}
