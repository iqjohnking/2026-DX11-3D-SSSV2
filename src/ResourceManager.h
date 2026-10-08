#pragma once

#include <memory>
#include <string>
#include <unordered_map>

#include "Texture.h"

class Shader;
class StaticModel;
class SoundData;

// 同じリソースを一度だけ読み込み、場面や物件へ共有する。
// 相対パスは実行ファイルの所在フォルダーを基準に解決する。
// Renderer の初期化後、ゲームのメインスレッドから使用する。
class ResourceManager final
{
public:
    static std::shared_ptr<ResourceManager> GetInstance();
    ~ResourceManager() = default;
    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    // キャッシュがあれば再利用する。失敗時は nullptr と error を返し、登録しない。
    std::shared_ptr<Texture> LoadTexture(const std::string& filePath, std::string& error,
        TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);
    std::shared_ptr<Shader> LoadShader(const std::string& vertexShaderPath,
        const std::string& pixelShaderPath, std::string& error);
    // 静的モデルのノード変換は頂点へ焼き込む。物件の Transform は共有しない。
    std::shared_ptr<StaticModel> LoadModel(const std::string& modelPath, std::string& error);

    // WAV の CPU データだけを共有する。再生状態は SoundManager が持つ。
    std::shared_ptr<SoundData> LoadSound(const std::string& filePath, std::string& error);

    // 場面と音声の Voice を破棄した後、Renderer を終了する前に呼び出す。
    // キャッシュの参照を外す。利用側が持つ shared_ptr は無効化しない。
    void Shutdown();

private:
    ResourceManager() = default;
    std::shared_ptr<Texture> LoadModelTexture(const TextureSource& source,
        const std::string& modelPath, std::string& error);

    std::unordered_map<std::string, std::shared_ptr<Texture>> m_Textures;
    std::unordered_map<std::string, std::shared_ptr<Shader>> m_Shaders;
    std::unordered_map<std::string, std::shared_ptr<StaticModel>> m_Models;
    std::unordered_map<std::string, std::shared_ptr<SoundData>> m_Sounds;
};
