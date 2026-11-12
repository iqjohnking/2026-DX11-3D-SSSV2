#pragma once

#include <cstdint>
#include <string>
#include <memory>

class SoundManager;

// 一つのオブジェクトが所有する再生位置。Voice は SoundManager が管理する。
class AudioSource final
{
public:
    AudioSource() = default;
    ~AudioSource();
    AudioSource(const AudioSource&) = delete;
    AudioSource& operator=(const AudioSource&) = delete;
    bool Play(const std::string& name);
    void Stop();
    bool Pause();
    bool Resume();
    bool IsFinished() const;
    bool IsPlaying(const std::string& name) const;

private:
    std::weak_ptr<SoundManager> m_Manager;
    std::uint64_t m_SourceId = 0;
    std::string m_SoundName;
};
