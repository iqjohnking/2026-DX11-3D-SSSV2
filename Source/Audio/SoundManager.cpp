#include "Audio/SoundManager.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "Audio/AudioSource.h"
#include "Audio/SoundData.h"

// ===== 準備 =====

std::shared_ptr<SoundManager> SoundManager::GetInstance()
{
    static std::shared_ptr<SoundManager> instance(new SoundManager());
    return instance;
}

SoundManager::~SoundManager()
{
    Shutdown();
}

SoundManager::SourceSlot::~SourceSlot()
{
    // Voice がデータを参照しなくなってから shared_ptr を解放する。
    if (Voice)
    {
        Voice->DestroyVoice();
    }
}

HRESULT SoundManager::Initialize()
{
    if (m_Engine)
    {
        return S_OK;
    }
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // 既に別の COM モードで初期化されている場合は、その初期化を利用する。
    if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE)
    {
        return comResult;
    }
    m_IsComInitialized = SUCCEEDED(comResult);
    HRESULT result = XAudio2Create(m_Engine.GetAddressOf(), 0);
    if (SUCCEEDED(result))
    {
        result = m_Engine->CreateMasteringVoice(&m_MasteringVoice);
    }
    if (FAILED(result))
    {
        Shutdown();
        return result;
    }
    m_MasteringVoice->SetVolume(m_MasterVolume);
    return S_OK;
}

std::uint64_t SoundManager::CreateSource()
{
    if (!m_Engine || m_NextSourceId == 0) return 0;
    const std::uint64_t sourceId = m_NextSourceId++;
    m_Sources.emplace(sourceId, std::make_unique<SourceSlot>());
    return sourceId;
}

bool SoundManager::SetSourceFade(std::uint64_t sourceId, float fade)
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end() || !std::isfinite(fade)) return false;
    SourceSlot& source = *found->second;
    source.Fade = std::clamp(fade, 0.0f, 1.0f);
    if (const SoundEntry* entry = FindSound(source.Name))
    {
        ApplyVolume(source, entry->Settings);
    }
    return true;
}

bool SoundManager::SetVolume(const std::string& name, float volume)
{
    SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry || !std::isfinite(volume))
    {
        return false;
    }
    entry->Settings.Volume = std::clamp(volume, 0.0f, XAUDIO2_MAX_VOLUME_LEVEL);
    for (const auto& [sourceId, source] : m_Sources)
    {
        if (source->Name == name)
        {
            ApplyVolume(*source, entry->Settings);
        }
    }
    return true;
}

void SoundManager::SetMasterVolume(float volume)
{
    if (!std::isfinite(volume))
    {
        return;
    }
    m_MasterVolume = std::clamp(volume, 0.0f, 1.0f);
    if (m_MasteringVoice)
    {
        m_MasteringVoice->SetVolume(m_MasterVolume);
    }
}

void SoundManager::SetBgmVolume(float volume)
{
    if (!std::isfinite(volume))
    {
        return;
    }
    m_BgmVolume = std::clamp(volume, 0.0f, 1.0f);
    ApplyAllVolumes();
}

void SoundManager::SetSeVolume(float volume)
{
    if (!std::isfinite(volume))
    {
        return;
    }
    m_SeVolume = std::clamp(volume, 0.0f, 1.0f);
    ApplyAllVolumes();
}

void SoundManager::SetBgmDucking(float multiplier)
{
    if (!std::isfinite(multiplier))
    {
        return;
    }
    m_BgmDucking = std::clamp(multiplier, 0.0f, 1.0f);
    ApplyAllVolumes();
}

// ===== 開始 =====

bool SoundManager::PlayOneShot(const std::string& name)
{
    const SoundEntry* definition = FindSound(name);
    if (!definition || definition->Settings.IsLooping)
    {
        OutputDebugStringA(("One-shot sound is missing or looping: " + name + "\n").c_str());
        return false;
    }
    std::unique_ptr<AudioSource> source = std::make_unique<AudioSource>();
    if (!source->Play(name)) return false;
    m_OneShots.push_back(std::move(source));
    return true;
}

bool SoundManager::PlaySource(std::uint64_t sourceId, const std::string& name)
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end()) return false;
    StopSource(sourceId);
    SoundEntry* definition = FindSound(name);
    if (!definition || definition->Variants.empty() || !m_Engine)
    {
        OutputDebugStringA(("Sound playback failed (not registered or unavailable): " + name + "\n").c_str());
        return false;
    }
    SourceSlot& source = *found->second;
    if (!StartPlayback(source, *definition, name))
    {
        StopSource(sourceId);
        return false;
    }
    source.Name = name;
    return true;
}

// ===== 毎フレーム =====

void SoundManager::Update()
{
    std::erase_if(m_OneShots, [](const std::unique_ptr<AudioSource>& source) { return source->IsFinished(); });
}

// ===== 終了 =====

void SoundManager::Shutdown()
{
    // 再生を終了してからファイルの共有参照と XAudio2 を解放する。
    m_OneShots.clear();
    m_Sources.clear();
    m_Sounds.clear();
    if (m_MasteringVoice)
    {
        m_MasteringVoice->DestroyVoice();
        m_MasteringVoice = nullptr;
    }
    m_Engine.Reset();
    if (m_IsComInitialized)
    {
        CoUninitialize();
        m_IsComInitialized = false;
    }
}

bool SoundManager::StopSource(std::uint64_t sourceId)
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end()) return false;
    SourceSlot& playback = *found->second;
    if (playback.Voice)
    {
        playback.Voice->DestroyVoice();
        playback.Voice = nullptr;
    }
    playback.Data.reset();
    playback.IsPaused = false;
    playback.Fade = 1.0f;
    found->second->Name.clear();
    return true;
}

// ===== 細部 =====

bool SoundManager::RegisterSound(
    const std::string& name,
    const std::shared_ptr<const SoundData>& sound,
    std::string& error,
    const SoundSettings& settings)
{
    return RegisterSound(name, std::vector<std::shared_ptr<const SoundData>>{sound}, error, settings);
}

bool SoundManager::RegisterSound(
    const std::string& name,
    const std::vector<std::shared_ptr<const SoundData>>& variants,
    std::string& error,
    const SoundSettings& settings)
{
    error.clear();
    if (!m_Engine || variants.empty() ||
        std::any_of(variants.begin(), variants.end(), [](const std::shared_ptr<const SoundData>& sound) { return !sound; }) || name.empty() || !std::isfinite(settings.Volume) ||
        settings.Volume < 0.0f || settings.Volume > XAUDIO2_MAX_VOLUME_LEVEL ||
        !std::isfinite(settings.MinSpeed) || !std::isfinite(settings.MaxSpeed) ||
        settings.MinSpeed < XAUDIO2_MIN_FREQ_RATIO || settings.MaxSpeed > XAUDIO2_MAX_FREQ_RATIO ||
        settings.MinSpeed > settings.MaxSpeed ||
        (settings.Category != SoundCategory::BGM && settings.Category != SoundCategory::SE))
    {
        error = "SoundManager, sound data or playback settings are invalid.";
        return false;
    }
    if (m_Sounds.contains(name))
    {
        error = "Sound name is already registered: " + name;
        return false;
    }
    std::unique_ptr<SoundEntry> entry = std::make_unique<SoundEntry>();
    entry->Variants = variants;
    entry->Settings = settings;
    IXAudio2SourceVoice* voice = nullptr;
    if (FAILED(m_Engine->CreateSourceVoice(&voice, &variants.front()->GetFormat(), 0, XAUDIO2_MAX_FREQ_RATIO)))
    {
        error = "Failed to create sound voice: " + name;
        return false;
    }
    voice->DestroyVoice();
    m_Sounds.emplace(name, std::move(entry));
    return true;
}

SoundManager::SoundEntry* SoundManager::FindSound(const std::string& name) const
{
    const std::unordered_map<std::string, std::unique_ptr<SoundEntry>>::const_iterator found = m_Sounds.find(name);
    if (found == m_Sounds.end())
    {
        return nullptr;
    }
    return found->second.get();
}

bool SoundManager::IsLooping(const std::string& name) const
{
    const SoundEntry* entry = FindSound(name);
    return entry && entry->Settings.IsLooping;
}

void SoundManager::DestroySource(std::uint64_t sourceId)
{
    m_Sources.erase(sourceId);
}

bool SoundManager::HasSource(std::uint64_t sourceId) const
{
    return m_Sources.contains(sourceId);
}

bool SoundManager::IsSourceFinished(std::uint64_t sourceId) const
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::const_iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end() || !found->second->Voice) return true;
    XAUDIO2_VOICE_STATE state{};
    found->second->Voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    return state.BuffersQueued == 0;
}

bool SoundManager::IsSourcePlaying(std::uint64_t sourceId) const
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::const_iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end() || found->second->IsPaused) return false;
    return !IsSourceFinished(sourceId);
}

float SoundManager::GetSourcePlayedSeconds(std::uint64_t sourceId) const
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::const_iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end() || !found->second->Voice || !found->second->Data) return 0.0f;
    // Voice は再生ごとに作り直すので、SamplesPlayed は今の再生の開始から数えた値になる。
    XAUDIO2_VOICE_STATE state{};
    found->second->Voice->GetState(&state);
    return static_cast<float>(static_cast<double>(state.SamplesPlayed) / found->second->Data->GetFormat().nSamplesPerSec);
}

bool SoundManager::PauseSource(std::uint64_t sourceId)
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end()) return false;
    SourceSlot& playback = *found->second;
    if (!playback.Voice || playback.IsPaused || IsSourceFinished(sourceId) || FAILED(playback.Voice->Stop())) return false;
    playback.IsPaused = true;
    return true;
}

bool SoundManager::ResumeSource(std::uint64_t sourceId)
{
    const std::unordered_map<std::uint64_t, std::unique_ptr<SourceSlot>>::iterator found = m_Sources.find(sourceId);
    if (found == m_Sources.end()) return false;
    SourceSlot& playback = *found->second;
    if (!playback.Voice || !playback.IsPaused || FAILED(playback.Voice->Start())) return false;
    playback.IsPaused = false;
    return true;
}

bool SoundManager::StartPlayback(SourceSlot& source, const SoundEntry& entry, const std::string& name)
{
    static std::mt19937 random(std::random_device{}());
    std::uniform_int_distribution<std::size_t> variant(0, entry.Variants.size() - 1);
    const std::shared_ptr<const SoundData> previousData = source.Data;
    source.Data = entry.Variants[variant(random)];
    if (!RecreateVoice(source, entry.Settings))
    {
        source.Data = previousData;
        OutputDebugStringA(("Sound playback failed (voice): " + name + "\n").c_str());
        return false;
    }
    std::uniform_real_distribution<float> speed(entry.Settings.MinSpeed, entry.Settings.MaxSpeed);
    if (FAILED(source.Voice->SetFrequencyRatio(speed(random))))
    {
        OutputDebugStringA(("Sound playback failed (speed): " + name + "\n").c_str());
        return false;
    }
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = source.Data->GetDataSize();
    buffer.pAudioData = source.Data->GetData();
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    buffer.LoopCount = entry.Settings.IsLooping ? XAUDIO2_LOOP_INFINITE : 0;
    if (FAILED(source.Voice->SubmitSourceBuffer(&buffer)) || FAILED(source.Voice->Start()))
    {
        OutputDebugStringA(("Sound playback failed (start): " + name + "\n").c_str());
        return false;
    }
    return true;
}

bool SoundManager::RecreateVoice(SourceSlot& source, const SoundSettings& settings)
{
    IXAudio2SourceVoice* voice = nullptr;
    if (FAILED(m_Engine->CreateSourceVoice(&voice, &source.Data->GetFormat(), 0, XAUDIO2_MAX_FREQ_RATIO)))
    {
        return false;
    }
    if (source.Voice)
    {
        source.Voice->DestroyVoice();
    }
    source.Voice = voice;
    source.IsPaused = false;
    ApplyVolume(source, settings);
    return true;
}

void SoundManager::ApplyVolume(SourceSlot& source, const SoundSettings& settings)
{
    const float group = (settings.Category == SoundCategory::BGM) ? m_BgmVolume * m_BgmDucking : m_SeVolume;
    if (source.Voice)
    {
        source.Voice->SetVolume(settings.Volume * group * source.Fade);
    }
}

void SoundManager::ApplyAllVolumes()
{
    for (const auto& [sourceId, source] : m_Sources)
    {
        if (const SoundEntry* entry = FindSound(source->Name))
        {
            ApplyVolume(*source, entry->Settings);
        }
    }
}
