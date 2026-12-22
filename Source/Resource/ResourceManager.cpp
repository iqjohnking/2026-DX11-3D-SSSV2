#include "Resource/ResourceManager.h"

#include <chrono>
#include <vector>

#include <Windows.h>

#include "Audio/SoundData.h"

#include "File/AssetPath.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Import/AnimationLoader.h"
#include "Graphics/Import/AssimpModelLoader.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Model/StaticModel.h"

namespace
{
    std::string DescribeAssetLoadError(const char* title, const std::string& path, const std::string& reason)
    {
        std::string message = title;
        if (path.empty())
        {
            message += "\nファイルパスが指定されていません。";
        }
        else if (reason.find(path) == std::string::npos)
        {
            message += "\n" + path;
        }
        if (!reason.empty())
        {
            message += "\n" + reason;
        }
        return message;
    }

    constexpr const char* kModelLoadError = "モデルを読み込めませんでした。";
    constexpr const char* kAnimationLoadError = "アニメーションを読み込めませんでした。";
    constexpr const char* kSoundLoadError = "音声ファイルを読み込めませんでした。";
}

// ===== 準備 =====

std::shared_ptr<ResourceManager> ResourceManager::GetInstance()
{
    static std::shared_ptr<ResourceManager> instance(new ResourceManager());
    return instance;
}

ResourceManager::~ResourceManager()
{
    CancelPreload();
}

std::shared_ptr<const Texture> ResourceManager::LoadTexture(
    const std::string& filePath,
    std::string& error,
    TextureSamplingMode samplingMode)
{
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    error.clear();
    std::string path;
    if (!AssetPath::Resolve(filePath, path, error))
    {
        return nullptr;
    }
    // 色用とマスク用では GPU の形式が異なるため、同じファイルでも区別する。
    const std::string key = "file|" + path +
        ((samplingMode == TextureSamplingMode::ColorSRGB) ? "|srgb" : "|raw");
    m_RequestedTextures.insert(key);
    if (const std::unordered_map<std::string, std::shared_ptr<const Texture>>::iterator found = m_Textures.find(key); found != m_Textures.end())
    {
        return found->second;
    }

    TextureSource source;
    source.Name = path;
    source.FilePath = path;
    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->Load(source, error, samplingMode))
    {
        return nullptr;
    }
    m_Textures.emplace(key, texture);
    return texture;
}

std::shared_ptr<const Shader> ResourceManager::LoadShader(
    const std::string& vertexShaderPath,
    const std::string& pixelShaderPath,
    std::string& error,
    bool isSkinned,
    const std::string& geometryShaderPath)
{
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    error.clear();
    std::string vertexPath, pixelPath, geometryPath;
    if (!AssetPath::Resolve(vertexShaderPath, vertexPath, error) ||
        !AssetPath::Resolve(pixelShaderPath, pixelPath, error))
    {
        return nullptr;
    }
    if (!geometryShaderPath.empty() && !AssetPath::Resolve(geometryShaderPath, geometryPath, error))
    {
        return nullptr;
    }
    const std::string key = vertexPath + "|" + pixelPath + (isSkinned ? "|skinned" : "|static") + "|" + geometryPath;
    if (const std::unordered_map<std::string, std::shared_ptr<const Shader>>::iterator found = m_Shaders.find(key); found != m_Shaders.end())
    {
        return found->second;
    }

    std::shared_ptr<Shader> shader = std::make_shared<Shader>();
    if (!shader->Create(vertexPath, pixelPath, error, isSkinned, geometryPath))
    {
        return nullptr;
    }
    m_Shaders.emplace(key, shader);
    return shader;
}

std::shared_ptr<const StaticModel> ResourceManager::LoadModel(
    const std::string& modelPath,
    std::string& error)
{
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    error.clear();
    std::string path;
    if (!AssetPath::Resolve(modelPath, path, error))
    {
        error = DescribeAssetLoadError(kModelLoadError, modelPath, error);
        return nullptr;
    }
    if (const std::unordered_map<std::string, std::shared_ptr<const StaticModel>>::iterator found = m_Models.find(path); found != m_Models.end())
    {
        return found->second;
    }

    AssimpModelLoader::ImportOptions options;
    options.IsNodeTransformBakingEnabled = true;
    std::optional<ModelData> data = AssimpModelLoader::Load(path, error, options);
    if (!data)
    {
        error = DescribeAssetLoadError(kModelLoadError, path, error);
        return nullptr;
    }
    std::vector<std::shared_ptr<const Texture>> textures(data->Materials.size());
    for (size_t i = 0; i < data->Materials.size(); ++i)
    {
        const ModelMaterialData& material = data->Materials[i];
        if (!material.DiffuseTexture)
        {
            continue;
        }
        std::string textureError;
        textures[i] = LoadModelTexture(*material.DiffuseTexture, path, textureError);
        // 画像だけ失敗した場合は、従来どおり材質の色で描画できるようにする。
        if (!textures[i])
        {
            data->Warnings.push_back("Material " + material.Name + ": " + textureError);
        }
    }
    std::shared_ptr<StaticModel> model = std::make_shared<StaticModel>();
    if (!model->Create(*data, textures, error))
    {
        error = DescribeAssetLoadError(kModelLoadError, path, error);
        return nullptr;
    }
    for (const std::string& warning : model->GetWarnings())
    {
        OutputDebugStringA((warning + "\n").c_str());
    }
    m_Models.emplace(path, model);
    return model;
}

std::shared_ptr<const SkinnedModel> ResourceManager::LoadSkinnedModel(const std::string& modelPath, std::string& error)
{
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    error.clear();
    std::string path;
    if (!AssetPath::Resolve(modelPath, path, error))
    {
        error = DescribeAssetLoadError(kModelLoadError, modelPath, error);
        return nullptr;
    }

    if (const std::unordered_map<std::string, std::shared_ptr<const SkinnedModel>>::iterator found = m_SkinnedModels.find(path); found != m_SkinnedModels.end())
    {
        return found->second;
    }
    std::optional<SkinnedModelData> data = AnimationLoader::LoadModel(path, error);
    if (!data)
    {
        error = DescribeAssetLoadError(kModelLoadError, path, error);
        return nullptr;
    }

    std::vector<std::shared_ptr<const Texture>> textures(data->Materials.size());
    for (std::size_t i = 0; i < data->Materials.size(); ++i)
    {
        const ModelMaterialData& material = data->Materials[i];
        if (!material.DiffuseTexture)
        {
            continue;
        }
        std::string textureError;
        textures[i] = LoadModelTexture(*material.DiffuseTexture, path, textureError);
        if (!textures[i])
        {
            data->Warnings.push_back("Material " + material.Name + ": " + textureError);
        }
    }
    std::shared_ptr<SkinnedModel> model = std::make_shared<SkinnedModel>();
    if (!model->Create(*data, textures, error))
    {
        error = DescribeAssetLoadError(kModelLoadError, path, error);
        return nullptr;
    }

    for (const std::string& warning : model->GetWarnings())
    {
        OutputDebugStringA((warning + "\n").c_str());
    }
    m_SkinnedModels.emplace(path, model);
    return model;
}

std::shared_ptr<const AnimationClip> ResourceManager::LoadAnimationClip(
    const std::string& modelPath,
    const std::string& animationPath,
    std::string& error,
    const std::string& animationName)
{
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    error.clear();
    std::string modelFile, animationFile;
    if (!AssetPath::Resolve(modelPath, modelFile, error))
    {
        error = DescribeAssetLoadError(kModelLoadError, modelPath, error);
        return nullptr;
    }
    if (!AssetPath::Resolve(animationPath, animationFile, error))
    {
        error = DescribeAssetLoadError(kAnimationLoadError, animationPath, error);
        return nullptr;
    }
    const std::string key = modelFile + "|" + animationFile + "|" + animationName;
    if (const std::unordered_map<std::string, std::shared_ptr<const AnimationClip>>::iterator found = m_AnimationClips.find(key); found != m_AnimationClips.end())
    {
        return found->second;
    }
    std::shared_ptr<const SkinnedModel> model = LoadSkinnedModel(modelFile, error);
    if (!model) return nullptr;

    std::optional<AnimationClip> data = AnimationLoader::LoadClip(animationFile, model->GetSkeleton(), error, animationName);
    if (!data)
    {
        error = DescribeAssetLoadError(kAnimationLoadError, animationFile, error);
        return nullptr;
    }

    std::shared_ptr<const AnimationClip> clip = std::make_shared<const AnimationClip>(std::move(*data));
    m_AnimationClips.emplace(key, clip);
    return clip;
}

std::shared_ptr<SoundData> ResourceManager::LoadSound(const std::string& filePath, std::string& error)
{
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    error.clear();
    std::string path;
    if (!AssetPath::Resolve(filePath, path, error))
    {
        error = DescribeAssetLoadError(kSoundLoadError, filePath, error);
        return nullptr;
    }
    if (const std::unordered_map<std::string, std::shared_ptr<SoundData>>::iterator found = m_Sounds.find(path); found != m_Sounds.end())
    {
        return found->second;
    }
    std::shared_ptr<SoundData> sound = SoundData::Load(path, error);
    if (!sound)
    {
        error = DescribeAssetLoadError(kSoundLoadError, path, error);
        return nullptr;
    }
    m_Sounds.emplace(path, sound);
    return sound;
}

// ===== 開始 =====

bool ResourceManager::BeginPreload(std::function<bool(const std::atomic_bool&, std::string&)> load, std::string& error)
{
    error.clear();
    if (m_Preload.valid())
    {
        error = "A resource preload is already running.";
        return false;
    }
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11Device* device = renderer ? renderer->GetDevice() : nullptr;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> uploadContext;
    if (!device || FAILED(device->CreateDeferredContext(0, uploadContext.GetAddressOf())))
    {
        error = "Could not create the resource upload context.";
        return false;
    }
    {
        std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
        m_RequestedTextures.clear();
    }
    m_PreloadCancelled = std::make_shared<std::atomic_bool>(false);
    try
    {
        m_Preload = std::async(std::launch::async, [load = std::move(load), cancelled = m_PreloadCancelled, uploadContext]()
        {
            PreloadResult result;
            Texture::ScopedUploadContext uploadScope(uploadContext.Get());
            try
            {
                result.IsSuccess = load && load(*cancelled, result.Error);
            }
            catch (const std::exception& exception) { result.Error = exception.what(); }
            catch (...) { result.Error = "Unexpected resource loading failure."; }
            // 中断時も、キャッシュへ入った画像の転送を最後まで確定する。
            result.IsUploadComplete = SUCCEEDED(uploadContext->FinishCommandList(FALSE, result.Uploads.GetAddressOf()));
            return result;
        });
    }
    catch (const std::exception& exception)
    {
        m_PreloadCancelled.reset();
        error = exception.what();
        return false;
    }
    return true;
}

// ===== 終了 =====

void ResourceManager::ReleaseUnusedTextures()
{
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    // モデルの画像はモデル側も参照を持つので、ここでは消えない。
    std::erase_if(m_Textures, [this](const auto& entry)
    {
        return entry.second.use_count() == 1 && !m_RequestedTextures.contains(entry.first);
    });
}

void ResourceManager::Shutdown()
{
    CancelPreload();
    std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
    // モデルが持つ画像の参照を先に外してから、画像側のキャッシュも解放する。
    m_AnimationClips.clear();
    m_SkinnedModels.clear();
    m_Models.clear();
    m_Shaders.clear();
    m_Textures.clear();
    m_RequestedTextures.clear();
    m_Sounds.clear();
}

bool ResourceManager::FinishPreload(std::string& error)
{
    if (!m_Preload.valid())
    {
        error = "No resource preload is running.";
        return false;
    }
    PreloadResult result = m_Preload.get();
    m_PreloadCancelled.reset();
    error = std::move(result.Error);
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11DeviceContext* context = renderer ? renderer->GetContext() : nullptr;
    if (!result.IsUploadComplete || !result.Uploads || !context)
    {
        // 転送が成立しない画像を、次の読み込みで再利用しない。
        std::lock_guard<std::recursive_mutex> lock(m_CacheMutex);
        m_AnimationClips.clear();
        m_SkinnedModels.clear();
        m_Models.clear();
        m_Shaders.clear();
        m_Textures.clear();
        // 読み込み自体も失敗した場合は、元の原因を先に表示する。
        if (!error.empty())
        {
            error += "\n\n";
        }
        if (!result.IsUploadComplete)
        {
            error += "リソース転送コマンドを確定できませんでした。";
        }
        else
        {
            error += "リソースの転送を適用できませんでした。";
        }
        return false;
    }
    context->ExecuteCommandList(result.Uploads.Get(), TRUE);
    if (!result.IsSuccess && error.empty())
    {
        error = "Resource loading was cancelled or failed.";
    }
    return result.IsSuccess && error.empty();
}

void ResourceManager::CancelPreload()
{
    if (m_PreloadCancelled)
    {
        m_PreloadCancelled->store(true);
    }
    if (m_Preload.valid())
    {
        std::string error;
        FinishPreload(error);
    }
}

// ===== 細部 =====

std::shared_ptr<const Texture> ResourceManager::LoadModelTexture(
    const TextureSource& source,
    const std::string& modelPath,
    std::string& error)
{
    if (source.Type == TextureSource::Kind::ExternalFile)
    {
        return LoadTexture(source.FilePath, error);
    }

    error.clear();
    // *0 などの内蔵画像名はモデルごとに重複する。モデルのパスも識別に使う。
    const std::string key = "embedded|" + modelPath + "|" + source.Name;
    if (const std::unordered_map<std::string, std::shared_ptr<const Texture>>::iterator found = m_Textures.find(key); found != m_Textures.end())
    {
        return found->second;
    }
    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->Load(source, error))
    {
        return nullptr;
    }
    m_Textures.emplace(key, texture);
    return texture;
}

bool ResourceManager::IsPreloadReady() const
{
    return m_Preload.valid() && m_Preload.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}
