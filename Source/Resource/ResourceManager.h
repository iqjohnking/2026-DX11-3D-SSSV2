#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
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

/// 読み込み済みのリソースを、パスと読み込み条件でキャッシュして共有する。
/// 受け取ったパスは File/AssetPath で実際の場所へ解決してから読む。解決の規則はそちらにまとめてある。
/// Game が開始・回収する一つの事前読み込みと、共用資源のキャッシュを管理する。
class ResourceManager final
{
public:
    static std::shared_ptr<ResourceManager> GetInstance();
    ~ResourceManager();
    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    /// 読み込み済みのテクスチャを読み取り専用で共有する。同じパスでも色用とデータ用は別に扱う。
    /// 失敗時は nullptr と理由を返し、キャッシュに登録しない。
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
    /// 完成した共有モデルは読み取り専用。Create で他の利用者の資源を書き換えない。
    /// 静的モデルのノード変換は頂点へ焼き込む。オブジェクトの Transform は共有しない。
    std::shared_ptr<const StaticModel> LoadModel(const std::string& modelPath, std::string& error);
    std::shared_ptr<const SkinnedModel> LoadSkinnedModel(const std::string& modelPath, std::string& error);
    /// 対象モデルの骨格へチャンネルを対応させる。キャッシュキーはモデルのパス、アニメーションのパス、スタック名。
    std::shared_ptr<const AnimationClip> LoadAnimationClip(
        const std::string& modelPath,
        const std::string& animationPath,
        std::string& error,
        const std::string& animationName = {});

    /// WAV の CPU データだけを共有する。再生状態は SoundManager が持つ。
    std::shared_ptr<SoundData> LoadSound(const std::string& filePath, std::string& error);

    /// 場面と音声の Voice を破棄した後、Renderer を終了する前に呼び出す。
    /// キャッシュの参照を外す。利用側が持つ shared_ptr は無効化しない。
    void Shutdown();
    /// 直前の BeginPreload 以降に要求されず、キャッシュ以外の誰も持っていない画像を解放する。
    /// 先読みしただけの画像を消さないよう、次の場面の初期化が終わってからゲーム側のスレッドで呼ぶ。
    void ReleaseUnusedTextures();
    /// 素材の読み込みを一件開始し、load を別スレッドで呼ぶ。画像の要求の記録もここから取り直す。
    /// load は渡された中断フラグを処理の区切りで確認し、中断時は false を返す。
    bool BeginPreload(std::function<bool(const std::atomic_bool&, std::string&)> load, std::string& error);
    /// 読み込み結果を待たずに受け取れる場合に true。失敗した結果も含む。
    bool IsPreloadReady() const;
    /// load の完了を待って結果を回収し、確定した画像転送を即時コンテキストへ送る。ゲーム側のスレッドから呼ぶ。
    bool FinishPreload(std::string& error);
    /// 中断フラグを立て、load が終わるまで待って結果を回収する。ゲーム側のスレッドから呼ぶ。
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
    std::shared_ptr<const Texture> LoadModelTexture(
        const TextureSource& source,
        const std::string& modelPath,
        std::string& error);

    std::future<PreloadResult> m_Preload;
    std::shared_ptr<std::atomic_bool> m_PreloadCancelled;
    std::recursive_mutex m_CacheMutex;

    std::unordered_map<std::string, std::shared_ptr<const Texture>> m_Textures;
    std::unordered_set<std::string> m_RequestedTextures;
    std::unordered_map<std::string, std::shared_ptr<const Shader>> m_Shaders;
    std::unordered_map<std::string, std::shared_ptr<const StaticModel>> m_Models;
    std::unordered_map<std::string, std::shared_ptr<const SkinnedModel>> m_SkinnedModels;
    std::unordered_map<std::string, std::shared_ptr<const AnimationClip>> m_AnimationClips;
    std::unordered_map<std::string, std::shared_ptr<SoundData>> m_Sounds;
};
