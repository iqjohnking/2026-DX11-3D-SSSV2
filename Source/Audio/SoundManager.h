#pragma once

#include <xaudio2.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class AudioSource;
class SoundData;

enum class SoundCategory { BGM, SE };

/// 素材名ごとの再生設定。再生速度は元の WAV のサンプル周波数に対する比率。
struct SoundSettings
{
    SoundCategory Category = SoundCategory::SE;
    bool IsLooping = false;
    float Volume = 1.0f;
    float MinSpeed = 1.0f;
    float MaxSpeed = 1.0f;
};

/// XAudio2 の初期化と再生制御。WAV の読み込みは ResourceManager / SoundData が担当する。
/// AudioSource ごとに独立した Voice を管理する。
/// Game と同じスレッドで初期化・操作・終了する。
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
    /// ループしない音を再生し、再生完了まで SoundManager が再生元を保持する。終了処理では途中でも停止する。
    bool PlayOneShot(const std::string& name);
    /// 再生を終えた単発音を回収する。Game が更新時に呼ぶ。
    void Update();
    bool HasSound(const std::string& name) const { return m_Sounds.contains(name); }
    bool IsLooping(const std::string& name) const;
    /// 各オブジェクトが独立して再生するための識別子。0 は無効。
    std::uint64_t CreateSource();
    void DestroySource(std::uint64_t sourceId);
    bool HasSource(std::uint64_t sourceId) const;
    bool PlaySource(std::uint64_t sourceId, const std::string& name);
    bool StopSource(std::uint64_t sourceId);
    bool PauseSource(std::uint64_t sourceId);
    bool ResumeSource(std::uint64_t sourceId);
    bool IsSourceFinished(std::uint64_t sourceId) const;
    bool IsSourcePlaying(std::uint64_t sourceId) const;
    /// 今の再生を始めてから進んだ素材の秒数。ループ分も足し続ける。音源がなければ 0。
    float GetSourcePlayedSeconds(std::uint64_t sourceId) const;
    /// 音源ごとの音量の倍率（0〜1）。次の再生で 1 に戻る。
    bool SetSourceFade(std::uint64_t sourceId, float fade);
    bool SetVolume(const std::string& name, float volume);
    void SetMasterVolume(float volume);
    void SetBgmVolume(float volume);
    void SetSeVolume(float volume);
    /// BGM の音量に掛ける一時的な倍率を 0～1 で指定する。
    void SetBgmDucking(float multiplier);

private:
    // 登録された共有素材と設定。再生状態は持たない。
    struct SoundEntry
    {
        std::vector<std::shared_ptr<const SoundData>> Variants;
        SoundSettings Settings;
    };
    // Voice が参照する音声データを再生中保持する。
    struct SourceSlot
    {
        ~SourceSlot();
        std::shared_ptr<const SoundData> Data;
        std::string Name;
        IXAudio2SourceVoice* Voice = nullptr;
        bool IsPaused = false;
        float Fade = 1.0f;
    };
    SoundManager() = default;
    SoundEntry* FindSound(const std::string& name) const;
    bool StartPlayback(SourceSlot& source, const SoundEntry& entry, const std::string& name);
    bool RecreateVoice(SourceSlot& source, const SoundSettings& settings);
    void ApplyVolume(SourceSlot& source, const SoundSettings& settings);
    void ApplyAllVolumes();

    Microsoft::WRL::ComPtr<IXAudio2> m_Engine;
    IXAudio2MasteringVoice* m_MasteringVoice = nullptr;
    std::unordered_map<std::string, std::unique_ptr<SoundEntry>> m_Sounds;
    std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>> m_Sources;
    std::vector<std::unique_ptr<AudioSource>> m_OneShots;
    // Shutdown 後も古い識別子を再利用しない。
    std::uint64_t m_NextSourceId = 1;
    bool m_IsComInitialized = false;
    float m_MasterVolume = 1.0f;
    float m_BgmVolume = 1.0f;
    float m_SeVolume = 1.0f;
    float m_BgmDucking = 1.0f;
};
