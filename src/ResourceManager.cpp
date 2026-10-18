#include "ResourceManager.h"

#include <filesystem>
#include <vector>
#include <Windows.h>

#include "AssimpModelLoader.h"
#include "AnimationLoader.h"
#include "Shader.h"
#include "StaticModel.h"
#include "SkinnedModel.h"
#include "SoundData.h"

bool ResourceManager::ResolvePath(const std::string& path, std::string& normalized, std::string& error)
{
    error.clear();
    normalized.clear();
    if (path.empty())
    {
        error = "Resource path is empty.";
        return false;
    }
    try
    {
        auto resolved = std::filesystem::path(std::u8string(path.begin(), path.end()));
        if (resolved.is_relative())
        {
            std::wstring executable(32768, L'\0');
            const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
            if (length == 0 || length >= executable.size())
            {
                error = "Failed to resolve the executable directory.";
                return false;
            }
            executable.resize(length);
            std::filesystem::path baseDirectory = std::filesystem::path(executable).parent_path();
            if (*resolved.begin() == L"assets")
            {
                // VS が指定した開発用素材を使う。未指定なら配布用の EXE/assets を使う。
                std::wstring assetRoot(32768, L'\0');
                const DWORD rootLength = GetEnvironmentVariableW(
                    L"SSS_ASSET_ROOT",
                    assetRoot.data(),
                    static_cast<DWORD>(assetRoot.size()));
                if (rootLength >= assetRoot.size())
                {
                    error = "SSS_ASSET_ROOT is too long.";
                    return false;
                }
                if (rootLength > 0)
                {
                    assetRoot.resize(rootLength);
                    baseDirectory = std::filesystem::path(assetRoot);
                    if (!baseDirectory.is_absolute())
                    {
                        error = "SSS_ASSET_ROOT must be an absolute path.";
                        return false;
                    }
                    resolved = resolved.lexically_relative(L"assets");
                }
            }
            resolved = baseDirectory / resolved;
        }
        const std::u8string utf8 = std::filesystem::absolute(resolved).lexically_normal().generic_u8string();
        normalized.assign(utf8.begin(), utf8.end());
        return true;
    }
    catch (const std::filesystem::filesystem_error& exception)
    {
        error = "Invalid resource path: " + path + " — " + exception.what();
        return false;
    }
}

std::shared_ptr<ResourceManager> ResourceManager::GetInstance()
{
    static std::shared_ptr<ResourceManager> instance(new ResourceManager());
    return instance;
}

std::shared_ptr<const Texture> ResourceManager::LoadTexture(
    const std::string& filePath,
    std::string& error,
    TextureSamplingMode samplingMode)
{
    error.clear();
    std::string path;
    if (!ResolvePath(filePath, path, error))
        return nullptr;
    // 色用とマスク用では GPU の形式が異なるため、同じファイルでも区別する。
    const std::string key = "file|" + path +
        ((samplingMode == TextureSamplingMode::ColorSRGB) ? "|srgb" : "|raw");
    if (const auto found = m_Textures.find(key); found != m_Textures.end())
        return found->second;

    TextureSource source;
    source.Name = path;
    source.FilePath = path;
    auto texture = std::make_shared<Texture>();
    if (!texture->Load(source, error, samplingMode))
        return nullptr;
    m_Textures.emplace(key, texture);
    return texture;
}

std::shared_ptr<const Texture> ResourceManager::LoadModelTexture(
    const TextureSource& source,
    const std::string& modelPath,
    std::string& error)
{
    if (source.Type == TextureSource::Kind::ExternalFile)
        return LoadTexture(source.FilePath, error);

    error.clear();
    // *0 などの内蔵画像名はモデルごとに重複する。モデルのパスも識別に使う。
    const std::string key = "embedded|" + modelPath + "|" + source.Name;
    if (const auto found = m_Textures.find(key); found != m_Textures.end())
        return found->second;
    auto texture = std::make_shared<Texture>();
    if (!texture->Load(source, error))
        return nullptr;
    m_Textures.emplace(key, texture);
    return texture;
}

std::shared_ptr<const Shader> ResourceManager::LoadShader(
    const std::string& vertexShaderPath,
    const std::string& pixelShaderPath,
    std::string& error,
    bool skinned,
    const std::string& geometryShaderPath)
{
    error.clear();
    std::string vertexPath, pixelPath, geometryPath;
    if (!ResolvePath(vertexShaderPath, vertexPath, error) ||
        !ResolvePath(pixelShaderPath, pixelPath, error))
        return nullptr;
    if (!geometryShaderPath.empty() && !ResolvePath(geometryShaderPath, geometryPath, error))
        return nullptr;
    const std::string key = vertexPath + "|" + pixelPath + (skinned ? "|skinned" : "|static") + "|" + geometryPath;
    if (const auto found = m_Shaders.find(key); found != m_Shaders.end())
        return found->second;

    auto shader = std::make_shared<Shader>();
    if (!shader->Create(vertexPath, pixelPath, error, skinned, geometryPath))
        return nullptr;
    m_Shaders.emplace(key, shader);
    return shader;
}

std::shared_ptr<const StaticModel> ResourceManager::LoadModel(
    const std::string& modelPath,
    std::string& error)
{
    error.clear();
    std::string path;
    if (!ResolvePath(modelPath, path, error))
        return nullptr;
    if (const auto found = m_Models.find(path); found != m_Models.end())
        return found->second;

    AssimpModelLoader::ImportOptions options;
    options.BakeNodeTransforms = true;
    std::optional<ModelData> data = AssimpModelLoader::Load(path, error, options);
    if (!data)
        return nullptr;
    std::vector<std::shared_ptr<const Texture>> textures(data->Materials.size());
    for (size_t i = 0; i < data->Materials.size(); ++i)
    {
        const ModelMaterialData& material = data->Materials[i];
        if (!material.DiffuseTexture)
            continue;
        std::string textureError;
        textures[i] = LoadModelTexture(*material.DiffuseTexture, path, textureError);
        // 画像だけ失敗した場合は、従来どおり材質の色で描画できるようにする。
        if (!textures[i])
            data->Warnings.push_back("Material " + material.Name + ": " + textureError);
    }
    auto model = std::make_shared<StaticModel>();
    if (!model->Create(*data, textures, error))
        return nullptr;
    for (const std::string& warning : model->GetWarnings())
        OutputDebugStringA((warning + "\n").c_str());
    m_Models.emplace(path, model);
    return model;
}

std::shared_ptr<const SkinnedModel> ResourceManager::LoadSkinnedModel(const std::string& modelPath, std::string& error)
{
    error.clear();
    std::string path;
    if (!ResolvePath(modelPath, path, error)) return nullptr;
    if (const auto found = m_SkinnedModels.find(path); found != m_SkinnedModels.end()) return found->second;
    std::optional<SkinnedModelData> data = AnimationLoader::LoadModel(path, error);
    if (!data) return nullptr;
    std::vector<std::shared_ptr<const Texture>> textures(data->Materials.size());
    for (std::size_t i = 0; i < data->Materials.size(); ++i)
    {
        const ModelMaterialData& material = data->Materials[i];
        if (!material.DiffuseTexture) continue;
        std::string textureError;
        textures[i] = LoadModelTexture(*material.DiffuseTexture, path, textureError);
        if (!textures[i])
            data->Warnings.push_back("Material " + material.Name + ": " + textureError);
    }
    auto model = std::make_shared<SkinnedModel>();
    if (!model->Create(*data, textures, error)) return nullptr;
    for (const std::string& warning : model->GetWarnings())
        OutputDebugStringA((warning + "\n").c_str());
    m_SkinnedModels.emplace(path, model);
    return model;
}

std::shared_ptr<const AnimationClip> ResourceManager::LoadAnimationClip(
    const std::string& modelPath,
    const std::string& animationPath,
    std::string& error,
    const std::string& animationName)
{
    error.clear();
    std::string modelFile, animationFile;
    if (!ResolvePath(modelPath, modelFile, error) || !ResolvePath(animationPath, animationFile, error))
        return nullptr;
    const std::string key = modelFile + "|" + animationFile + "|" + animationName;
    if (const auto found = m_AnimationClips.find(key); found != m_AnimationClips.end()) return found->second;
    std::shared_ptr<const SkinnedModel> model = LoadSkinnedModel(modelFile, error);
    if (!model) return nullptr;
    std::optional<AnimationClip> data = AnimationLoader::LoadClip(animationFile, model->GetSkeleton(), error, animationName);
    if (!data) return nullptr;
    auto clip = std::make_shared<const AnimationClip>(std::move(*data));
    m_AnimationClips.emplace(key, clip);
    return clip;
}

std::shared_ptr<SoundData> ResourceManager::LoadSound(const std::string& filePath, std::string& error)
{
    error.clear();
    std::string path;
    if (!ResolvePath(filePath, path, error))
        return nullptr;
    if (const auto found = m_Sounds.find(path); found != m_Sounds.end())
        return found->second;
    std::shared_ptr<SoundData> sound = SoundData::Load(path, error);
    if (!sound)
        return nullptr;
    m_Sounds.emplace(path, sound);
    return sound;
}

void ResourceManager::Shutdown()
{
    // モデルが持つ画像の参照を先に外してから、画像側のキャッシュも解放する。
    m_AnimationClips.clear();
    m_SkinnedModels.clear();
    m_Models.clear();
    m_Shaders.clear();
    m_Textures.clear();
    m_Sounds.clear();
}
