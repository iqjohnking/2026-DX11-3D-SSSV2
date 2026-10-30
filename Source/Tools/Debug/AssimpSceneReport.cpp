#include "Tools/Debug/AssimpSceneReport.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>

#include <ostream>

#include <assimp/material.h>
#include <assimp/scene.h>

namespace AssimpSceneReport
{
    namespace
    {
        void Vector3(std::ostream& out, const aiVector3D& value)
        {
            out << '(' << value.x << ", " << value.y << ", " << value.z << ')';
        }

        void Color(std::ostream& out, const aiColor4D& value)
        {
            out << '(' << value.r << ", " << value.g << ", "
                << value.b << ", " << value.a << ')';
        }

        void Matrix(
            std::ostream& out,
            const aiMatrix4x4& value,
            const std::string& indent)
        {
            out << indent << '[' << value.a1 << ", " << value.a2 << ", "
                << value.a3 << ", " << value.a4 << "]\n";
            out << indent << '[' << value.b1 << ", " << value.b2 << ", "
                << value.b3 << ", " << value.b4 << "]\n";
            out << indent << '[' << value.c1 << ", " << value.c2 << ", "
                << value.c3 << ", " << value.c4 << "]\n";
            out << indent << '[' << value.d1 << ", " << value.d2 << ", "
                << value.d3 << ", " << value.d4 << "]\n";
        }

        void Node(std::ostream& out, const aiNode* node, unsigned int depth)
        {
            if (node == nullptr)
            {
                return;
            }

            const std::string indent(depth * 2, ' ');
            out << indent << "- Node: \"" << node->mName.C_Str() << "\"\n";
            out << indent << "  Mesh indices:";
            if (node->mNumMeshes == 0)
            {
                out << " none";
            }
            for (unsigned int i = 0; i < node->mNumMeshes; ++i)
            {
                out << ' ' << node->mMeshes[i];
            }
            out << "\n" << indent << "  Transform:\n";
            Matrix(out, node->mTransformation, indent + "    ");

            for (unsigned int i = 0; i < node->mNumChildren; ++i)
            {
                Node(out, node->mChildren[i], depth + 1);
            }
        }

        const char* TextureType(aiTextureType type)
        {
            switch (type)
            {
            case aiTextureType_DIFFUSE: return "Diffuse";
            case aiTextureType_SPECULAR: return "Specular";
            case aiTextureType_AMBIENT: return "Ambient";
            case aiTextureType_EMISSIVE: return "Emissive";
            case aiTextureType_HEIGHT: return "Height";
            case aiTextureType_NORMALS: return "Normals";
            case aiTextureType_SHININESS: return "Shininess";
            case aiTextureType_OPACITY: return "Opacity";
            case aiTextureType_DISPLACEMENT: return "Displacement";
            case aiTextureType_LIGHTMAP: return "Lightmap";
            case aiTextureType_REFLECTION: return "Reflection";
            case aiTextureType_BASE_COLOR: return "BaseColor";
            case aiTextureType_NORMAL_CAMERA: return "NormalCamera";
            case aiTextureType_EMISSION_COLOR: return "EmissionColor";
            case aiTextureType_METALNESS: return "Metalness";
            case aiTextureType_DIFFUSE_ROUGHNESS: return "Roughness";
            case aiTextureType_AMBIENT_OCCLUSION: return "AmbientOcclusion";
            case aiTextureType_UNKNOWN: return "Unknown";
            default: return "Other";
            }
        }

        void Textures(std::ostream& out, const aiMaterial* material)
        {
            for (int value = static_cast<int>(aiTextureType_DIFFUSE);
                value <= static_cast<int>(aiTextureType_UNKNOWN);
                ++value)
            {
                const aiTextureType type = static_cast<aiTextureType>(value);
                const unsigned int count = material->GetTextureCount(type);
                if (count == 0)
                {
                    continue;
                }

                out << "  Textures " << TextureType(type)
                    << " (" << count << "):\n";
                for (unsigned int i = 0; i < count; ++i)
                {
                    aiString path;
                    aiTextureMapping mapping = aiTextureMapping_UV;
                    unsigned int uvIndex = 0;
                    float blend = 1.0f;
                    aiTextureOp operation = aiTextureOp_Multiply;
                    aiTextureMapMode modes[3] = {};
                    const aiReturn result = material->GetTexture(
                        type,
                        i,
                        &path,
                        &mapping,
                        &uvIndex,
                        &blend,
                        &operation,
                        modes);

                    out << "    [" << i << "] Path=\"" << path.C_Str()
                        << "\", UV=" << uvIndex
                        << ", Mapping=" << static_cast<int>(mapping)
                        << ", Blend=" << blend
                        << ", Operation=" << static_cast<int>(operation)
                        << ", MapMode=(" << static_cast<int>(modes[0]) << ", "
                        << static_cast<int>(modes[1]) << ", "
                        << static_cast<int>(modes[2]) << ')'
                        << ", Read=" << ((result == AI_SUCCESS) ? "OK" : "Failed")
                        << "\n";
                }
            }
        }

        void Meshes(std::ostream& out, const aiScene* scene)
        {
            out << "MESHES\n------\n";
            for (unsigned int meshIndex = 0;
                meshIndex < scene->mNumMeshes;
                ++meshIndex)
            {
                const aiMesh* mesh = scene->mMeshes[meshIndex];
                aiVector3D min(std::numeric_limits<float>::max());
                aiVector3D max(std::numeric_limits<float>::lowest());
                for (unsigned int i = 0; i < mesh->mNumVertices; ++i)
                {
                    const aiVector3D& p = mesh->mVertices[i];
                    min.x = std::min(min.x, p.x);
                    min.y = std::min(min.y, p.y);
                    min.z = std::min(min.z, p.z);
                    max.x = std::max(max.x, p.x);
                    max.y = std::max(max.y, p.y);
                    max.z = std::max(max.z, p.z);
                }

                out << '[' << meshIndex << "] \"" << mesh->mName.C_Str() << "\"\n";
                out << "  Material index: " << mesh->mMaterialIndex << "\n";
                out << "  Primitive types: 0x" << std::hex
                    << mesh->mPrimitiveTypes << std::dec << "\n";
                out << "  Vertices: " << mesh->mNumVertices << "\n";
                out << "  Faces: " << mesh->mNumFaces << "\n";
                out << "  Bones: " << mesh->mNumBones << "\n";
                out << "  Morph targets: " << mesh->mNumAnimMeshes << "\n";
                out << "  Normals: " << (mesh->HasNormals() ? "yes" : "no") << "\n";
                out << "  Tangents: "
                    << (mesh->HasTangentsAndBitangents() ? "yes" : "no") << "\n";
                out << "  AABB min: ";
                Vector3(out, min);
                out << "\n  AABB max: ";
                Vector3(out, max);
                out << "\n";

                for (unsigned int channel = 0;
                    channel < AI_MAX_NUMBER_OF_TEXTURECOORDS;
                    ++channel)
                {
                    if (mesh->HasTextureCoords(channel))
                    {
                        out << "  UV channel " << channel << ": components="
                            << mesh->mNumUVComponents[channel] << "\n";
                    }
                }
                for (unsigned int channel = 0;
                    channel < AI_MAX_NUMBER_OF_COLOR_SETS;
                    ++channel)
                {
                    if (mesh->HasVertexColors(channel))
                    {
                        out << "  Vertex color channel " << channel << ": yes\n";
                    }
                }
                for (unsigned int boneIndex = 0;
                    boneIndex < mesh->mNumBones;
                    ++boneIndex)
                {
                    const aiBone* bone = mesh->mBones[boneIndex];
                    out << "  Bone [" << boneIndex << "] \""
                        << bone->mName.C_Str() << "\", weights="
                        << bone->mNumWeights << "\n";
                    out << "    Offset matrix:\n";
                    Matrix(out, bone->mOffsetMatrix, "      ");
                }
                out << "\n";
            }
        }

        void Materials(std::ostream& out, const aiScene* scene)
        {
            out << "MATERIALS\n---------\n";
            for (unsigned int index = 0; index < scene->mNumMaterials; ++index)
            {
                const aiMaterial* material = scene->mMaterials[index];
                out << '[' << index << "] \"" << material->GetName().C_Str() << "\"\n";

                aiColor4D color;
                const struct ColorProperty
                {
                    const char* name;
                    const char* key;
                    unsigned int type;
                    unsigned int propertyIndex;
                } properties[] = {
                    { "Ambient", AI_MATKEY_COLOR_AMBIENT },
                    { "Diffuse", AI_MATKEY_COLOR_DIFFUSE },
                    { "Specular", AI_MATKEY_COLOR_SPECULAR },
                    { "Emissive", AI_MATKEY_COLOR_EMISSIVE }
                };

                for (const ColorProperty& property : properties)
                {
                    if (aiGetMaterialColor(
                        material,
                        property.key,
                        property.type,
                        property.propertyIndex,
                        &color) == AI_SUCCESS)
                    {
                        out << "  " << property.name << ": ";
                        Color(out, color);
                        out << "\n";
                    }
                }

                float value = 0.0f;
                if (aiGetMaterialFloat(
                    material,
                    AI_MATKEY_SHININESS,
                    &value) == AI_SUCCESS)
                {
                    out << "  Shininess: " << value << "\n";
                }
                if (aiGetMaterialFloat(
                    material,
                    AI_MATKEY_OPACITY,
                    &value) == AI_SUCCESS)
                {
                    out << "  Opacity: " << value << "\n";
                }
                Textures(out, material);
                out << "\n";
            }
        }

        void Animations(std::ostream& out, const aiScene* scene)
        {
            out << "ANIMATIONS\n----------\n";
            for (unsigned int index = 0; index < scene->mNumAnimations; ++index)
            {
                const aiAnimation* animation = scene->mAnimations[index];
                out << '[' << index << "] \"" << animation->mName.C_Str() << "\"\n";
                out << "  Duration ticks: " << animation->mDuration << "\n";
                out << "  Ticks per second: " << animation->mTicksPerSecond << "\n";
                out << "  Node channels: " << animation->mNumChannels << "\n";
                out << "  Mesh channels: " << animation->mNumMeshChannels << "\n";
                out << "  Morph mesh channels: "
                    << animation->mNumMorphMeshChannels << "\n";
                for (unsigned int channelIndex = 0;
                    channelIndex < animation->mNumChannels;
                    ++channelIndex)
                {
                    const aiNodeAnim* channel = animation->mChannels[channelIndex];
                    out << "  Channel [" << channelIndex << "] \""
                        << channel->mNodeName.C_Str() << "\": position="
                        << channel->mNumPositionKeys << ", rotation="
                        << channel->mNumRotationKeys << ", scaling="
                        << channel->mNumScalingKeys << "\n";
                }
                out << "\n";
            }
        }
    }

    bool Write(
        const aiScene* scene,
        const std::string& modelPath,
        unsigned int postProcessFlags)
    {
        if (scene == nullptr)
        {
            return false;
        }

        const std::filesystem::path path =
            std::filesystem::path(std::u8string(modelPath.begin(), modelPath.end())).concat(".assimp.txt");
        std::ofstream out(path, std::ios::out | std::ios::trunc);
        if (!out)
        {
            std::cerr << "Assimp report: failed to open " << modelPath << ".assimp.txt" << '\n';
            return false;
        }

        out << std::fixed << std::setprecision(6);
        out << "ASSIMP MODEL REPORT\n===================\n";
        out << "Source: " << modelPath << "\n";
        out << "Post-process flags: 0x" << std::hex << postProcessFlags
            << std::dec << "\n";
        out << "Scene flags: 0x" << std::hex << scene->mFlags << std::dec << "\n\n";
        out << "SUMMARY\n-------\n";
        out << "Meshes: " << scene->mNumMeshes << "\n";
        out << "Materials: " << scene->mNumMaterials << "\n";
        out << "Animations: " << scene->mNumAnimations << "\n";
        out << "Embedded textures: " << scene->mNumTextures << "\n";
        out << "Lights: " << scene->mNumLights << "\n";
        out << "Cameras: " << scene->mNumCameras << "\n\n";

        out << "NODE HIERARCHY\n--------------\n";
        Node(out, scene->mRootNode, 0);
        out << "\n";
        Meshes(out, scene);
        Materials(out, scene);
        Animations(out, scene);

        out << "EMBEDDED TEXTURES\n-----------------\n";
        for (unsigned int i = 0; i < scene->mNumTextures; ++i)
        {
            const aiTexture* texture = scene->mTextures[i];
            out << '[' << i << "] Filename=\"" << texture->mFilename.C_Str()
                << "\", Width=" << texture->mWidth
                << ", Height=" << texture->mHeight
                << ", FormatHint=\"" << texture->achFormatHint << "\"\n";
        }
        out << "\nLIGHTS\n------\n";
        for (unsigned int i = 0; i < scene->mNumLights; ++i)
        {
            const aiLight* light = scene->mLights[i];
            out << '[' << i << "] \"" << light->mName.C_Str()
                << "\", Type=" << static_cast<int>(light->mType) << "\n";
            out << "  Position: ";
            Vector3(out, light->mPosition);
            out << "\n  Direction: ";
            Vector3(out, light->mDirection);
            out << "\n";
        }
        out << "\nCAMERAS\n-------\n";
        for (unsigned int i = 0; i < scene->mNumCameras; ++i)
        {
            const aiCamera* camera = scene->mCameras[i];
            out << '[' << i << "] \"" << camera->mName.C_Str()
                << "\", FOV=" << camera->mHorizontalFOV
                << ", Near=" << camera->mClipPlaneNear
                << ", Far=" << camera->mClipPlaneFar
                << ", Aspect=" << camera->mAspect << "\n";
            out << "  Position: ";
            Vector3(out, camera->mPosition);
            out << "\n  LookAt: ";
            Vector3(out, camera->mLookAt);
            out << "\n  Up: ";
            Vector3(out, camera->mUp);
            out << "\n";
        }

        std::cout << "Assimp report: " << path.string() << '\n';
        return true;
    }
}
