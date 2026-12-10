#pragma once

#include <cstdint>
#include <string>
#include <memory>

class SoundManager;

/// 一つのオブジェクトが所有する再生位置。Voice は SoundManager が管理する。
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
    /// 再生中の音量の倍率（0〜1）。次の Play で 1 に戻る。
    void SetFade(float fade);
    /// 現在の再生が終わったかを調べる。音源がなければ true。
    bool IsFinished() const;
    bool IsPlaying(const std::string& name) const;
    /// 今の再生を始めてから進んだ素材の秒数。音源がなければ 0。
    float GetPlayedSeconds() const;

private:
    std::weak_ptr<SoundManager> m_Manager;
    std::uint64_t m_SourceId = 0;
    std::string m_SoundName;
};
