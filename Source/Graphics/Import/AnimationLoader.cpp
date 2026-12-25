#include "Graphics/Import/AnimationLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <set>
#include <utility>

#include <assimp/config.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include "Graphics/Animation/SkinningConstants.h"
#include "Graphics/Import/AssimpConverter.h"

using namespace DirectX::SimpleMath;

namespace
{
constexpr unsigned int kImportFlags = aiProcess_ConvertToLeftHanded |
    aiProcess_Triangulate | aiProcess_CalcTangentSpace;

// Assimp の列ベクトル用行列を、SimpleMath の行ベクトル用へ転置する。
Matrix ToMatrix(const aiMatrix4x4& value)
{
    return Matrix(
        value.a1,
        value.b1,
        value.c1,
        value.d1,
        value.a2,
        value.b2,
        value.c2,
        value.d2,
        value.a3,
        value.b3,
        value.c3,
        value.d3,
        value.a4,
        value.b4,
        value.c4,
        value.d4);
}

bool IsSameBindOffset(const Matrix& first, const Matrix& second)
{
    // FBX の小さな丸め差で同じ骨が増えないよう、行列の要素を許容差付きで比べる。
    constexpr float kOffsetTolerance = 0.01f;
    const DirectX::XMVECTOR tolerance = DirectX::XMVectorReplicate(kOffsetTolerance);
    const DirectX::XMMATRIX firstRows = first;
    const DirectX::XMMATRIX secondRows = second;
    for (int row = 0; row < 4; ++row)
    {
        if (!DirectX::XMVector4NearEqual(firstRows.r[row], secondRows.r[row], tolerance))
        {
            return false;
        }
    }
    return true;
}

void AddNodes(const aiNode& node, int parent, Skeleton& skeleton)
{
    const int index = static_cast<int>(skeleton.Nodes.size());
    SkeletonNode item;
    item.Name = node.mName.C_Str();
    item.ParentIndex = parent;
    item.Local = ToMatrix(node.mTransformation);
    item.Global = (parent >= 0) ? item.Local * skeleton.Nodes[parent].Global : item.Local;
    skeleton.Nodes.push_back(std::move(item));
    for (unsigned int i = 0; i < node.mNumChildren; ++i)
    {
        AddNodes(*node.mChildren[i], index, skeleton);
    }
}

void InsertWeight(SkinnedVertex3D& vertex, std::uint32_t bone, float weight)
{
    if (!std::isfinite(weight) || weight <= 0.0f)
    {
        return;
    }
    // V1 と同じく、大きい四つを残す。全ての骨を読んだ後に正規化する。
    for (int slot = 0; slot < 4; ++slot)
    {
        if (weight > vertex.BoneWeights[slot])
        {
            for (int next = 3; next > slot; --next)
            {
                vertex.BoneIndices[next] = vertex.BoneIndices[next - 1];
                vertex.BoneWeights[next] = vertex.BoneWeights[next - 1];
            }
            vertex.BoneIndices[slot] = bone;
            vertex.BoneWeights[slot] = weight;
            break;
        }
    }
}

// Assimp は変形後の形をそのまま持つので、元の形との差へ直し、動く頂点だけを残す。
// 材質で分かれた片方だけが動くモーフも、並びを揃えるため空のまま残す。
bool ReadMorphTargets(const aiMesh& source, SkinnedMeshData& mesh, std::string& error)
{
    constexpr float kDeltaEpsilon = 1.0e-5f;
    for (unsigned int i = 0; i < source.mNumAnimMeshes; ++i)
    {
        const aiAnimMesh& target = *source.mAnimMeshes[i];
        MorphTargetData morph;
        morph.Name = target.mName.C_Str();
        if (!target.HasPositions() || target.mNumVertices != source.mNumVertices)
        {
            error = "Invalid morph target: " + mesh.Name + "." + morph.Name;
            return false;
        }
        const bool hasNormals = source.HasNormals() && target.HasNormals();
        for (unsigned int vertex = 0; vertex < source.mNumVertices; ++vertex)
        {
            const aiVector3D position = target.mVertices[vertex] - source.mVertices[vertex];
            const aiVector3D normal = hasNormals ? target.mNormals[vertex] - source.mNormals[vertex] : aiVector3D();
            if (position.Length() <= kDeltaEpsilon && normal.Length() <= kDeltaEpsilon)
            {
                continue;
            }
            morph.Vertices.push_back({vertex, Vector3(position.x, position.y, position.z), Vector3(normal.x, normal.y, normal.z)});
        }
        mesh.MorphTargets.push_back(std::move(morph));
    }
    return true;
}

// V1 と同じ前面投影を、材質で分割された同じ顔メッシュの UV1 へ補完する。
void CompleteFaceSDFUVs(const aiScene& scene, SkinnedModelData& model)
{
    const aiMesh* faceMesh = nullptr;
    for (unsigned int i = 0; i < scene.mNumMeshes; ++i)
    {
        const aiMesh* mesh = scene.mMeshes[i];
        if (mesh->mNumVertices > 0 && mesh->HasTextureCoords(1) &&
            std::string(scene.mMaterials[mesh->mMaterialIndex]->GetName().C_Str()) == "MAT_FaceSDF")
        {
            faceMesh = mesh;
            break;
        }
    }
    if (!faceMesh) return;

    const auto [minX, maxX] = std::minmax_element(
        faceMesh->mVertices,
        faceMesh->mVertices + faceMesh->mNumVertices,
        [](const aiVector3D& a, const aiVector3D& b) { return a.x < b.x; });
    const auto [minY, maxY] = std::minmax_element(
        faceMesh->mVertices,
        faceMesh->mVertices + faceMesh->mNumVertices,
        [](const aiVector3D& a, const aiVector3D& b) { return a.y < b.y; });
    if (maxX->x - minX->x < 1.0e-6f || maxY->y - minY->y < 1.0e-6f) return;

    const aiVector3D* uv = faceMesh->mTextureCoords[1];
    const Vector2 scale(
        (uv[maxX - faceMesh->mVertices].x - uv[minX - faceMesh->mVertices].x) / (maxX->x - minX->x),
        (uv[maxY - faceMesh->mVertices].y - uv[minY - faceMesh->mVertices].y) / (maxY->y - minY->y));
    const Vector2 offset(
        uv[minX - faceMesh->mVertices].x - minX->x * scale.x,
        uv[minY - faceMesh->mVertices].y - minY->y * scale.y);
    for (SkinnedMeshData& mesh : model.Meshes)
    {
        if (mesh.Name != faceMesh->mName.C_Str() || model.Materials[mesh.MaterialIndex].Name == "MAT_FaceSDF")
        {
            continue;
        }
        for (SkinnedVertex3D& vertex : mesh.Vertices)
        {
            const Vector3& position = vertex.Vertex.Position;
            vertex.Vertex.Uv1 = {position.x * scale.x + offset.x, position.y * scale.y + offset.y};
        }
    }
}

// 顔の外輪郭だけ幅を変えられるよう、顔の頂点の Color.r を 0、それ以外を 1 にする。
// あごの線は、肌と材質が分かれた底の面が描く。肌の縁と同じ位置の頂点も顔に含める。
void MarkFaceOutline(SkinnedModelData& model)
{
    std::set<std::array<float, 3>> facePositions;
    for (const SkinnedMeshData& mesh : model.Meshes)
    {
        if (model.Materials[mesh.MaterialIndex].Name != "MAT_FaceSDF")
        {
            continue;
        }
        for (const SkinnedVertex3D& vertex : mesh.Vertices)
        {
            const Vector3& position = vertex.Vertex.Position;
            facePositions.insert({position.x, position.y, position.z});
        }
    }
    if (facePositions.empty()) return;

    for (SkinnedMeshData& mesh : model.Meshes)
    {
        for (SkinnedVertex3D& vertex : mesh.Vertices)
        {
            const Vector3& position = vertex.Vertex.Position;
            const bool isFace = facePositions.contains({position.x, position.y, position.z});
            vertex.Vertex.Color.x = isFace ? 0.0f : 1.0f;
        }
    }
}
}

// ===== モデルの読み込み =====

std::optional<SkinnedModelData> AnimationLoader::LoadModel(const std::string& filename, std::string& error)
{
    error.clear();
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(filename, kImportFlags);
    if (!scene || !scene->mRootNode || !scene->HasMeshes())
    {
        error = "Skinned model import failed: " + filename + " — " + importer.GetErrorString();
        return std::nullopt;
    }
    SkinnedModelData result;
    Skeleton& skeleton = result.SkeletonData;
    AddNodes(*scene->mRootNode, -1, skeleton);
    skeleton.RootInverse = skeleton.Nodes.front().Global.Invert();

    const std::u8string directory = std::filesystem::path(std::u8string(filename.begin(), filename.end())).parent_path().u8string();
    const std::string textureDirectory(directory.begin(), directory.end());
    for (unsigned int i = 0; i < scene->mNumMaterials; ++i)
    {
        // 静的モデルと同じ材質の読み方を使う。画像だけ失敗しても骨格・形状を保持する。
        ModelMaterialData data = AssimpConverter::ToMaterialData(*scene, *scene->mMaterials[i], textureDirectory, result.Warnings);
        data.Parameters.FaceSDFEnable = data.Name == "MAT_FaceSDF";
        result.Materials.push_back(std::move(data));
    }

    for (unsigned int i = 0; i < scene->mNumMeshes; ++i)
    {
        const aiMesh& source = *scene->mMeshes[i];
        if (!source.HasPositions() || source.mMaterialIndex >= result.Materials.size())
        {
            error = "Invalid skinned mesh: " + std::string(source.mName.C_Str());
            return std::nullopt;
        }
        SkinnedMeshData mesh;
        mesh.Name = source.mName.C_Str();
        mesh.MaterialIndex = source.mMaterialIndex;
        mesh.Vertices.resize(source.mNumVertices);
        for (unsigned int vertex = 0; vertex < source.mNumVertices; ++vertex)
        {
            mesh.Vertices[vertex].Vertex = AssimpConverter::ToVertex(source, vertex);
        }
        if (!ReadMorphTargets(source, mesh, error)) return std::nullopt;

        for (unsigned int face = 0; face < source.mNumFaces; ++face)
        {
            const aiFace& triangle = source.mFaces[face];
            if (triangle.mNumIndices != 3)
            {
                continue;
            }
            for (unsigned int corner = 0; corner < 3; ++corner)
            {
                if (triangle.mIndices[corner] >= mesh.Vertices.size())
                {
                    error = "Skinned mesh index is out of range: " + mesh.Name;
                    return std::nullopt;
                }
                mesh.Indices.push_back(triangle.mIndices[corner]);
            }
        }
        for (unsigned int iBone = 0; iBone < source.mNumBones; ++iBone)
        {
            const aiBone& bone = *source.mBones[iBone];
            const std::string name = bone.mName.C_Str();
            const int node = skeleton.FindNodeIndex(name);
            if (node < 0)
            {
                error = "Missing bone node: " + name;
                return std::nullopt;
            }
            const Matrix offset = ToMatrix(bone.mOffsetMatrix);
            // 同じ骨でも、メッシュごとに逆バインド行列が異なる場合は別の番号を使う。
            const auto found = std::find_if(skeleton.Bones.begin(), skeleton.Bones.end(),
                [node, &offset](const SkeletonBone& entry)
                {
                    return entry.NodeIndex == node && IsSameBindOffset(entry.Offset, offset);
                });
            const std::uint32_t index = static_cast<std::uint32_t>(found - skeleton.Bones.begin());
            if (found == skeleton.Bones.end())
            {
                if (skeleton.Bones.size() >= SkinningConstants::kMaxBones)
                {
                    error = "Bone limit exceeded: " + name;
                    return std::nullopt;
                }
                skeleton.Bones.push_back({name, node, offset});
            }
            for (unsigned int weight = 0; weight < bone.mNumWeights; ++weight)
            {
                const aiVertexWeight& value = bone.mWeights[weight];
                if (value.mVertexId >= mesh.Vertices.size())
                {
                    error = "Bone vertex index is out of range: " + name;
                    return std::nullopt;
                }
                InsertWeight(mesh.Vertices[value.mVertexId], index, value.mWeight);
            }
        }
        for (SkinnedVertex3D& vertex : mesh.Vertices)
        {
            float total = 0.0f;
            for (float weight : vertex.BoneWeights)
            {
                total += weight;
            }
            if (total > 0.0f)
            {
                for (float& weight : vertex.BoneWeights)
                {
                    weight /= total;
                }
            }
        }
        if (!mesh.Indices.empty())
        {
            result.Meshes.push_back(std::move(mesh));
        }
    }
    CompleteFaceSDFUVs(*scene, result);
    MarkFaceOutline(result);
    if (result.Meshes.empty() || skeleton.Bones.empty())
    {
        error = "Model has no skinned triangles: " + filename;
        return std::nullopt;
    }
    return result;
}

// ===== アニメーションの読み込み =====

std::optional<AnimationClip> AnimationLoader::LoadClip(
    const std::string& filename,
    const Skeleton& skeleton,
    std::string& error,
    const std::string& animationName)
{
    error.clear();
    Assimp::Importer importer;
    // V1 と同じ設定。先頭の bind-pose stack によって action が消えないようにする。
    importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_OPTIMIZE_EMPTY_ANIMATION_CURVES, false);
    const aiScene* scene = importer.ReadFile(filename, kImportFlags);
    if (!scene || !scene->HasAnimations())
    {
        error = "Animation import failed: " + filename + " — " + importer.GetErrorString();
        return std::nullopt;
    }
    const aiAnimation* selected = nullptr;
    for (unsigned int i = 0; i < scene->mNumAnimations; ++i)
    {
        const aiAnimation* candidate = scene->mAnimations[i];
        const std::string name = candidate->mName.C_Str();
        if (animationName.empty() || name == animationName || name.ends_with("|" + animationName))
        {
            selected = candidate;
            break;
        }
    }
    if (!selected || !std::isfinite(selected->mDuration) || selected->mDuration <= 0.0 || !selected->mNumChannels)
    {
        error = "Animation has no playable keys or requested stack was not found: " + filename;
        return std::nullopt;
    }
    AnimationClip result;
    result.Name = selected->mName.C_Str();
    result.Duration = selected->mDuration;
    result.TicksPerSecond = (selected->mTicksPerSecond > 0.0) ? selected->mTicksPerSecond : 24.0;
    for (unsigned int i = 0; i < selected->mNumChannels; ++i)
    {
        const aiNodeAnim& source = *selected->mChannels[i];
        const int node = skeleton.FindNodeIndex(source.mNodeName.C_Str());
        if (node < 0)
        {
            continue;
        }
        AnimationChannel channel;
        channel.NodeIndex = node;
        for (unsigned int key = 0; key < source.mNumPositionKeys; ++key)
        {
            const aiVectorKey& value = source.mPositionKeys[key];
            channel.Positions.push_back({value.mTime, Vector3(value.mValue.x, value.mValue.y, value.mValue.z)});
        }
        for (unsigned int key = 0; key < source.mNumRotationKeys; ++key)
        {
            const aiQuatKey& value = source.mRotationKeys[key];
            channel.Rotations.push_back({value.mTime, Quaternion(value.mValue.x, value.mValue.y, value.mValue.z, value.mValue.w)});
        }
        for (unsigned int key = 0; key < source.mNumScalingKeys; ++key)
        {
            const aiVectorKey& value = source.mScalingKeys[key];
            channel.Scales.push_back({value.mTime, Vector3(value.mValue.x, value.mValue.y, value.mValue.z)});
        }
        result.Channels.push_back(std::move(channel));
    }
    if (result.Channels.empty())
    {
        error = "Animation does not match the model skeleton: " + filename;
        return std::nullopt;
    }
    return result;
}
