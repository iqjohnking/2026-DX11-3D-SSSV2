#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <atomic>
#include <functional>
#include <future>
#include <mutex>

#include "Graphics/Material/Texture.h"

class Shader;
class StaticModel;
class SkinnedModel;
class AnimationClip;
class SoundData;

// 同じリソースを一度だけ読み込み、場面やオブジェクトへ共有する。
// 素材は SSS_ASSET_ROOT、未指定なら EXE/assets から読む。他の相対パスは EXE 基準。
// Game が開始・回収する一つの事前読み込みと、共用資源のキャッシュを管理する。
class ResourceManager final
{
public:
    static std::shared_ptr<ResourceManager> GetInstance();
    ~ResourceManager();
    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    // UTF-8 の絶対パスへ統一する。フォントにも共用し、GPU は必要としない。
    static bool ResolvePath(const std::string& path, std::string& normalized, std::string& error);

    // 完成したテクスチャ・Shader は読み取り専用。SetGpu は共有資源を変更しない。
    // キャッシュがあれば再利用する。失敗時は nullptr と error を返し、登録しない。
    std::shared_ptr<const Texture> LoadTexture(
        const std::string& filePath,
        std::string& error,
        TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);
    std::shared_ptr<const Shader> LoadShader(
        const std::string& vertexShaderPath,
        const std::string& pixelShaderPath,
        std::string& error,
        bool isSkinned = false,
        const std::string& geometryShaderPath = {});
    // 完成した共有モデルは読み取り専用。Create で他の利用者の資源を書き換えない。
    // 静的モデルのノード変換は頂点へ焼き込む。オブジェクトの Transform は共有しない。
    std::shared_ptr<const StaticModel> LoadModel(const std::string& modelPath, std::string& error);
    std::shared_ptr<const SkinnedModel> LoadSkinnedModel(const std::string& modelPath, std::string& error);
    // チャンネル番号はモデルの骨格に依存するため、モデルと animation stack をキーに含める。
    std::shared_ptr<const AnimationClip> LoadAnimationClip(
        const std::string& modelPath,
        const std::string& animationPath,
        std::string& error,
        const std::string& animationName = {});

    // WAV の CPU データだけを共有する。再生状態は SoundManager が持つ。
    std::shared_ptr<SoundData> LoadSound(const std::string& filePath, std::string& error);

    // 場面と音声の Voice を破棄した後、Renderer を終了する前に呼び出す。
    // キャッシュの参照を外す。利用側が持つ shared_ptr は無効化しない。
    void Shutdown();
    bool BeginPreload(std::function<bool(const std::atomic_bool&, std::string&)> load, std::string& error);
    bool IsPreloadReady() const;
    bool FinishPreload(std::string& error);
    void CancelPreload();

private:
    ResourceManager() = default;
    struct PreloadResult
    {
        bool IsSuccess = false;
        bool IsUploadComplete = false;
        std::string Error;
        Microsoft::WRL::ComPtr<ID3D11CommandList> Uploads;
    };
    std::future<PreloadResult> m_Preload;
    std::shared_ptr<std::atomic_bool> m_PreloadCancelled;
    std::recursive_mutex m_CacheMutex;
    std::shared_ptr<const Texture> LoadModelTexture(
        const TextureSource& source,
        const std::string& modelPath,
        std::string& error);

    std::unordered_map<std::string, std::shared_ptr<const Texture>> m_Textures;
    std::unordered_map<std::string, std::shared_ptr<const Shader>> m_Shaders;
    std::unordered_map<std::string, std::shared_ptr<const StaticModel>> m_Models;
    std::unordered_map<std::string, std::shared_ptr<const SkinnedModel>> m_SkinnedModels;
    std::unordered_map<std::string, std::shared_ptr<const AnimationClip>> m_AnimationClips;
    std::unordered_map<std::string, std::shared_ptr<SoundData>> m_Sounds;
};
