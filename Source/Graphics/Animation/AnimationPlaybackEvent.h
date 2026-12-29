#pragma once

#include <cstdint>
#include <string>

enum class AnimationEventRepeat { Once, EachLoop };

// 音の繰り返しは素材側で設定する。ここでは停止する時点だけを指定する。
enum class SoundPlayback { Default, OneShot, UntilPhaseEnd, UntilActionEnd, UntilAnimationEnd };

// 旧設定は単発音を最後まで鳴らし、循環音だけを動作側で止める。
inline SoundPlayback ResolvePlayback(SoundPlayback playback, bool isLooping, SoundPlayback loopDefault)
{
    if (playback != SoundPlayback::Default) return playback;
    return isLooping ? loopDefault : SoundPlayback::OneShot;
}

/// 共有クリップを変更せず、再生側の設定で編集できるイベント位置。
struct AnimationEventMarker
{
    double ClipRatio = 0.0;
    std::string Name;
    AnimationEventRepeat Repeat = AnimationEventRepeat::Once;
    SoundPlayback Playback = SoundPlayback::Default;
};

using AnimationPlaybackId = std::uint64_t;

enum class AnimationPlaybackEventKind { Marker, Finished };

/// 再生は通知だけを作る。意味と実行可否は受け取った動作が決める。
struct AnimationPlaybackEvent
{
    AnimationPlaybackId PlaybackId = 0;
    AnimationPlaybackEventKind Kind = AnimationPlaybackEventKind::Marker;
    std::string Name;
    SoundPlayback Playback = SoundPlayback::Default;
};
