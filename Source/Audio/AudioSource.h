#pragma once

#include <cstdint>
#include <string>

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
    bool IsPlaying(const std::string& name) const;

private:
    std::uint64_t m_SourceId = 0;
    std::string m_SoundName;
};
