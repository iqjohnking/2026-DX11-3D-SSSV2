#pragma once

#include <xaudio2.h>
#include <wrl/client.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class SoundData;

enum class SoundCategory { BGM, SE };

struct SoundSettings
{
    SoundCategory Category = SoundCategory::SE;
    bool IsLooping = false;
    float Volume = 1.0f;
    float MinSpeed = 1.0f;
    float MaxSpeed = 1.0f;
};

// XAudio2 の初期化と再生制御。WAV の読み込みは ResourceManager / SoundData が担当する。
// 同じ名前につき一つの Voice を持ち、Play は先頭から再生し直す。
// Game と同じスレッドで初期化・操作・終了する。
class SoundManager final
{
public:
    static std::shared_ptr<SoundManager> GetInstance();
    ~SoundManager();
    SoundManager(const SoundManager&) = delete;
    SoundManager& operator=(const SoundManager&) = delete;

    HRESULT Initialize();
    void Shutdown();
    bool RegisterSound(
        const std::string& name,
        const std::shared_ptr<const SoundData>& sound,
        std::string& error,
        const SoundSettings& settings = {});
    bool RegisterSound(
        const std::string& name,
        const std::vector<std::shared_ptr<const SoundData>>& variants,
        std::string& error,
        const SoundSettings& settings);
    void UnregisterSound(const std::string& name);
    bool Play(const std::string& name);
    bool IsLooping(const std::string& name) const;
    // Stop は先頭へ戻す。Pause / Resume は再生位置を維持する。
    bool Stop(const std::string& name);
    bool Pause(const std::string& name);
    bool Resume(const std::string& name);
    bool IsFinished(const std::string& name) const;
    bool SetSpeed(const std::string& name, float ratio);
    bool SetVolume(const std::string& name, float volume);
    void SetMasterVolume(float volume);
    void SetBgmVolume(float volume);
    void SetSeVolume(float volume);
    void SetBgmDucking(float multiplier);

private:
    struct SoundEntry
    {
        ~SoundEntry();
        std::shared_ptr<const SoundData> Data;
        std::vector<std::shared_ptr<const SoundData>> Variants;
        SoundSettings Settings;
        IXAudio2SourceVoice* Voice = nullptr;
        bool IsPaused = false;
    };
    SoundManager() = default;
    SoundEntry* FindSound(const std::string& name) const;
    bool RecreateVoice(SoundEntry& entry);
    void ApplyVolume(SoundEntry& entry);
    void ApplyAllVolumes();

    Microsoft::WRL::ComPtr<IXAudio2> m_Engine;
    IXAudio2MasteringVoice* m_MasteringVoice = nullptr;
    std::unordered_map<std::string, std::unique_ptr<SoundEntry>> m_Sounds;
    bool m_IsComInitialized = false;
    float m_MasterVolume = 1.0f;
    float m_BgmVolume = 1.0f;
    float m_SeVolume = 1.0f;
    float m_BgmDucking = 1.0f;
};
