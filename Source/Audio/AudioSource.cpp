#include "Audio/AudioSource.h"

#include <memory>
#include "Audio/SoundManager.h"

// ===== 準備 =====

AudioSource::~AudioSource()
{
    if (m_SourceId == 0) return;
    if (const std::shared_ptr<SoundManager> sounds = m_Manager.lock())
    {
        sounds->DestroySource(m_SourceId);
    }
}

void AudioSource::SetFade(float fade)
{
    if (m_SourceId == 0) return;
    if (const std::shared_ptr<SoundManager> sounds = m_Manager.lock())
    {
        sounds->SetSourceFade(m_SourceId, fade);
    }
}

// ===== 開始 =====

bool AudioSource::Play(const std::string& name)
{
    const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance();
    if (!sounds) return false;
    m_Manager = sounds;
    if (!sounds->HasSource(m_SourceId))
    {
        m_SourceId = sounds->CreateSource();
    }
    if (m_SourceId == 0) return false;
    m_SoundName.clear();
    if (!sounds->PlaySource(m_SourceId, name)) return false;
    m_SoundName = name;
    return true;
}

// ===== 終了 =====

void AudioSource::Stop()
{
    if (m_SourceId != 0)
    {
        if (const std::shared_ptr<SoundManager> sounds = m_Manager.lock())
        {
            sounds->StopSource(m_SourceId);
        }
    }
    m_SoundName.clear();
}

// ===== 細部 =====

bool AudioSource::IsPlaying(const std::string& name) const
{
    if (m_SourceId == 0 || m_SoundName != name) return false;
    const std::shared_ptr<SoundManager> sounds = m_Manager.lock();
    return sounds && sounds->IsSourcePlaying(m_SourceId);
}

bool AudioSource::Pause()
{
    const std::shared_ptr<SoundManager> sounds = m_Manager.lock();
    return sounds && sounds->PauseSource(m_SourceId);
}

bool AudioSource::Resume()
{
    const std::shared_ptr<SoundManager> sounds = m_Manager.lock();
    return sounds && sounds->ResumeSource(m_SourceId);
}

float AudioSource::GetPlayedSeconds() const
{
    const std::shared_ptr<SoundManager> sounds = m_Manager.lock();
    return sounds ? sounds->GetSourcePlayedSeconds(m_SourceId) : 0.0f;
}

bool AudioSource::IsFinished() const
{
    const std::shared_ptr<SoundManager> sounds = m_Manager.lock();
    return !sounds || sounds->IsSourceFinished(m_SourceId);
}
