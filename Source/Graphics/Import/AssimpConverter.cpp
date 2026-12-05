#include "Graphics/Import/AssimpConverter.h"

#include <filesystem>
#include <limits>

#include <assimp/material.h>
#include <assimp/mesh.h>
#include <assimp/scene.h>
#include <assimp/vector3.h>

using namespace DirectX::SimpleMath;

namespace AssimpConverter
{
aiVector3D BuildFallbackTangent(const aiVector3D& normal)
{
    aiVector3D tangent = normal ^ aiVector3D(0.0f, 1.0f, 0.0f);
    if (tangent.SquareLength() < 1.0e-6f)
    {
        tangent = normal ^ aiVector3D(1.0f, 0.0f, 0.0f);
    }
    if (tangent.SquareLength() < 1.0e-6f)
    {
        return aiVector3D(1.0f, 0.0f, 0.0f);
    }
    tangent.Normalize();
    return tangent;
}

MaterialData ToMaterial(const aiMaterial& material)
{
    aiColor4D ambient(0.0f, 0.0f, 0.0f, 0.0f);
    aiColor4D diffuse(1.0f, 1.0f, 1.0f, 1.0f);
    aiColor4D specular(0.0f, 0.0f, 0.0f, 0.0f);
    aiColor4D emission(0.0f, 0.0f, 0.0f, 0.0f);
    float shininess = 0.0f;
    if (AI_SUCCESS != aiGetMaterialColor(&material, AI_MATKEY_COLOR_AMBIENT, &ambient))
    {
        ambient = aiColor4D(0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (AI_SUCCESS != aiGetMaterialColor(&material, AI_MATKEY_COLOR_DIFFUSE, &diffuse))
    {
        diffuse = aiColor4D(1.0f, 1.0f, 1.0f, 1.0f);
    }
    if (AI_SUCCESS != aiGetMaterialColor(&material, AI_MATKEY_COLOR_SPECULAR, &specular))
    {
        specular = aiColor4D(0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (AI_SUCCESS != aiGetMaterialColor(&material, AI_MATKEY_COLOR_EMISSIVE, &emission))
    {
        emission = aiColor4D(0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (AI_SUCCESS != aiGetMaterialFloat(&material, AI_MATKEY_SHININESS, &shininess))
    {
        shininess = 0.0f;
    }

    MaterialData result{};
    result.Ambient = Color(ambient.r, ambient.g, ambient.b, ambient.a);
    result.Diffuse = Color(diffuse.r, diffuse.g, diffuse.b, diffuse.a);
    result.Specular = Color(specular.r, specular.g, specular.b, specular.a);
    result.Emission = Color(emission.r, emission.g, emission.b, emission.a);
    result.Shininess = shininess;
    // GPU テクスチャの作成に成功するまでは、画像を使用しない。
    result.TextureEnable = FALSE;
    return result;
}

std::string ResolveTexturePath(const std::string& importedPath, const std::string& textureDirectory)
{
    // FBX に保存された Windows の区切りも、同じファイル名として扱う。
    std::string normalizedPath = importedPath;
    for (char& character : normalizedPath)
    {
        if (character == '\\')
        {
            character = '/';
        }
    }
    const std::filesystem::path imported = std::filesystem::path(std::u8string(normalizedPath.begin(), normalizedPath.end()));
    const std::filesystem::path directory = std::filesystem::path(std::u8string(textureDirectory.begin(), textureDirectory.end()));
    std::error_code fileError;
    // 相対参照は子フォルダを保つ。作者 PC の絶対参照は、同梱画像を先に探す。
    std::filesystem::path resolved = directory / (imported.is_absolute() ? imported.filename() : imported);
    if (!std::filesystem::is_regular_file(resolved, fileError))
    {
        if (imported.is_absolute() && std::filesystem::is_regular_file(imported, fileError))
        {
            resolved = imported;
        }
        else
        {
            // 存在しない .fbm フォルダなどの参照は、同梱の同名画像へ回退する。
            const std::filesystem::path fallback = directory / imported.filename();
            if (std::filesystem::is_regular_file(fallback, fileError))
            {
                resolved = fallback;
            }
        }
    }
    // インポート後に作業フォルダが変わっても、同じ画像を読み込めるようにする。
    const std::filesystem::path absolute = std::filesystem::absolute(resolved, fileError);
    if (!fileError)
    {
        resolved = absolute;
    }
    const std::u8string utf8 = resolved.u8string();
    return std::string(utf8.begin(), utf8.end());
}

std::optional<TextureSource> ToTextureSource(
    const aiScene& scene,
    const std::string& importedPath,
    const std::string& textureDirectory,
    std::string& error)
{
    error.clear();
    if (importedPath.empty())
    {
        error = "Texture reference is empty.";
        return std::nullopt;
    }
    TextureSource result;
    result.Name = importedPath;
    if (const aiTexture* embedded = scene.GetEmbeddedTexture(importedPath.c_str()))
    {
        if (embedded->pcData == nullptr || embedded->mWidth == 0)
        {
            error = "Embedded texture is empty: " + importedPath;
            return std::nullopt;
        }
        if (embedded->mHeight == 0)
        {
            // mWidth は画像ファイルのバイト数。Importer の破棄後も使えるようコピーする。
            result.Type = TextureSource::Kind::EncodedImage;
            const unsigned char* bytes = reinterpret_cast<const unsigned char*>(embedded->pcData);
            result.Bytes.assign(bytes, bytes + embedded->mWidth);
        }
        else
        {
            // aiTexel は BGRA の並び。メンバーを読み、共通の RGBA 配列へ変換する。
            const size_t width = embedded->mWidth;
            const size_t height = embedded->mHeight;
            if (width > (std::numeric_limits<size_t>::max)() / height / 4)
            {
                error = "Embedded texture dimensions overflow: " + importedPath;
                return std::nullopt;
            }
            result.Type = TextureSource::Kind::RgbaPixels;
            result.Width = embedded->mWidth;
            result.Height = embedded->mHeight;
            result.Bytes.resize(width * height * 4);
            for (size_t i = 0; i < width * height; ++i)
            {
                const aiTexel& pixel = embedded->pcData[i];
                result.Bytes[i * 4] = pixel.r;
                result.Bytes[i * 4 + 1] = pixel.g;
                result.Bytes[i * 4 + 2] = pixel.b;
                result.Bytes[i * 4 + 3] = pixel.a;
            }
        }
    }
    else
    {
        if (importedPath.front() == '*')
        {
            error = "Texture reference is invalid: " + importedPath;
            return std::nullopt;
        }
        try
        {
            result.FilePath = ResolveTexturePath(importedPath, textureDirectory);
            std::error_code fileError;
            const std::filesystem::path path = std::filesystem::path(std::u8string(result.FilePath.begin(), result.FilePath.end()));
            if (!std::filesystem::is_regular_file(path, fileError))
            {
                error = "Texture file not found: " + result.FilePath;
                return std::nullopt;
            }
        }
        catch (const std::filesystem::filesystem_error& exception)
        {
            error = "Invalid texture path: " + importedPath + " — " + exception.what();
            return std::nullopt;
        }
    }
    return result;
}

ModelMaterialData ToMaterialData(
    const aiScene& scene,
    const aiMaterial& material,
    const std::string& textureDirectory,
    std::vector<std::string>& outWarnings)
{
    ModelMaterialData data;
    data.Name = material.GetName().C_Str();
    data.Parameters = ToMaterial(material);
    // 第一版は diffuse の先頭スロットだけを使用する。失敗しても別のスロットへ切り替えない。
    if (material.GetTextureCount(aiTextureType_DIFFUSE) > 0)
    {
        aiString path;
        if (material.GetTexture(aiTextureType_DIFFUSE, 0, &path) == AI_SUCCESS)
        {
            std::string textureError;
            data.DiffuseTexture = ToTextureSource(
                scene,
                path.C_Str(),
                textureDirectory,
                textureError);
            if (!data.DiffuseTexture)
            {
                outWarnings.push_back("Material " + data.Name + ": " + textureError);
            }
        }
        else
        {
            outWarnings.push_back("Material " + data.Name + ": diffuse texture reference is invalid.");
        }
    }
    return data;
}

Vertex3D ToVertex(const aiMesh& mesh, unsigned int vertexIndex)
{
    Vertex3D vertex{};
    vertex.Position =
        Vector3(mesh.mVertices[vertexIndex].x, mesh.mVertices[vertexIndex].y, mesh.mVertices[vertexIndex].z);

    const aiVector3D normal = mesh.HasNormals() ? mesh.mNormals[vertexIndex] : aiVector3D(0.0f, 1.0f, 0.0f);
    vertex.Normal = Vector3(normal.x, normal.y, normal.z);

    const aiVector3D tangent =
        mesh.HasTangentsAndBitangents() ? mesh.mTangents[vertexIndex] : BuildFallbackTangent(normal);
    vertex.Tangent = Vector3(tangent.x, tangent.y, tangent.z);
    vertex.Color = mesh.HasVertexColors(0) ? Color(
        mesh.mColors[0][vertexIndex].r,
        mesh.mColors[0][vertexIndex].g,
        mesh.mColors[0][vertexIndex].b,
        mesh.mColors[0][vertexIndex].a)
                                           : Color(1.0f, 1.0f, 1.0f, 1.0f);
    if (mesh.HasTextureCoords(0))
    {
        vertex.Uv = Vector2(mesh.mTextureCoords[0][vertexIndex].x, mesh.mTextureCoords[0][vertexIndex].y);
    }
    vertex.Uv1 = mesh.HasTextureCoords(1)
                     ? Vector2(mesh.mTextureCoords[1][vertexIndex].x, mesh.mTextureCoords[1][vertexIndex].y)
                     : vertex.Uv;
    return vertex;
}
}
