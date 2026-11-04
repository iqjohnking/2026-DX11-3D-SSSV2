#include "Audio/SoundManager.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "Audio/SoundData.h"

std::shared_ptr<SoundManager> SoundManager::GetInstance()
{
    static std::shared_ptr<SoundManager> instance(new SoundManager());
    return instance;
}

SoundManager::~SoundManager()
{
    Shutdown();
}

SoundManager::SoundEntry::~SoundEntry()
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

void SoundManager::Shutdown()
{
    // 再生を終了してからファイルの共有参照と XAudio2 を解放する。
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
    entry->Data = variants.front();
    entry->Settings = settings;
    if (!RecreateVoice(*entry))
    {
        error = "Failed to create sound voice: " + name;
        return false;
    }
    m_Sounds.emplace(name, std::move(entry));
    return true;
}

void SoundManager::UnregisterSound(const std::string& name)
{
    m_Sounds.erase(name);
}

SoundManager::SoundEntry* SoundManager::FindSound(const std::string& name) const
{
    const std::unordered_map<std::string, std::unique_ptr<SoundEntry>>::const_iterator found = m_Sounds.find(name);
    return (found == m_Sounds.end()) ? nullptr : found->second.get();
}

bool SoundManager::Play(const std::string& name)
{
    SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry || entry->Variants.empty())
    {
        OutputDebugStringA(("Sound playback failed (not registered): " + name + "\n").c_str());
        return false;
    }

    static std::mt19937 random(std::random_device{}());
    std::uniform_int_distribution<std::size_t> variant(0, entry->Variants.size() - 1);
    entry->Data = entry->Variants[variant(random)];
    if (!RecreateVoice(*entry))
    {
        OutputDebugStringA(("Sound playback failed (voice): " + name + "\n").c_str());
        return false;
    }

    std::uniform_real_distribution<float> speed(entry->Settings.MinSpeed, entry->Settings.MaxSpeed);
    if (FAILED(entry->Voice->SetFrequencyRatio(speed(random))))
    {
        OutputDebugStringA(("Sound playback failed (speed): " + name + "\n").c_str());
        return false;
    }

    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = entry->Data->GetDataSize();
    buffer.pAudioData = entry->Data->GetData();
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    buffer.LoopCount = entry->Settings.IsLooping ? XAUDIO2_LOOP_INFINITE : 0;
    if (FAILED(entry->Voice->SubmitSourceBuffer(&buffer)) || FAILED(entry->Voice->Start()))
    {
        OutputDebugStringA(("Sound playback failed (start): " + name + "\n").c_str());
        return false;
    }
    return true;
}

bool SoundManager::Stop(const std::string& name)
{
    SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry)
    {
        return false;
    }
    if (entry->Voice)
    {
        entry->Voice->DestroyVoice();
        entry->Voice = nullptr;
    }
    entry->IsPaused = false;
    return true;
}

bool SoundManager::Pause(const std::string& name)
{
    SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry || !entry->Voice || IsFinished(name) || FAILED(entry->Voice->Stop()))
    {
        return false;
    }
    entry->IsPaused = true;
    return true;
}

bool SoundManager::Resume(const std::string& name)
{
    SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry || !entry->Voice || !entry->IsPaused || FAILED(entry->Voice->Start()))
    {
        return false;
    }
    entry->IsPaused = false;
    return true;
}

bool SoundManager::IsFinished(const std::string& name) const
{
    const SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry || !entry->Voice)
    {
        return true;
    }
    XAUDIO2_VOICE_STATE state{};
    entry->Voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    return state.BuffersQueued == 0;
}

bool SoundManager::SetSpeed(const std::string& name, float ratio)
{
    SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry || !entry->Voice || !std::isfinite(ratio))
    {
        return false;
    }
    return SUCCEEDED(entry->Voice->SetFrequencyRatio(std::clamp(ratio, XAUDIO2_MIN_FREQ_RATIO, XAUDIO2_MAX_FREQ_RATIO)));
}

bool SoundManager::SetVolume(const std::string& name, float volume)
{
    SoundManager::SoundEntry* entry = FindSound(name);
    if (!entry || !std::isfinite(volume))
    {
        return false;
    }
    entry->Settings.Volume = std::clamp(volume, 0.0f, XAUDIO2_MAX_VOLUME_LEVEL);
    ApplyVolume(*entry);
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

bool SoundManager::RecreateVoice(SoundEntry& entry)
{
    IXAudio2SourceVoice* voice = nullptr;
    if (FAILED(m_Engine->CreateSourceVoice(&voice, &entry.Data->GetFormat(), 0, XAUDIO2_MAX_FREQ_RATIO)))
    {
        return false;
    }
    // Stop は非同期なので、再生し直すときは旧 Voice を破棄して位置を確実に戻す。
    if (entry.Voice)
    {
        entry.Voice->DestroyVoice();
    }
    entry.Voice = voice;
    entry.IsPaused = false;
    ApplyVolume(entry);
    return true;
}

void SoundManager::ApplyVolume(SoundEntry& entry)
{
    const float group = (entry.Settings.Category == SoundCategory::BGM) ? m_BgmVolume * m_BgmDucking : m_SeVolume;
    if (entry.Voice)
    {
        entry.Voice->SetVolume(entry.Settings.Volume * group);
    }
}

void SoundManager::ApplyAllVolumes()
{
    for (const auto& [name, entry] : m_Sounds)
        ApplyVolume(*entry);
}

bool SoundManager::IsLooping(const std::string& name) const
{
    const SoundEntry* entry = FindSound(name);
    return entry && entry->Settings.IsLooping;
}
