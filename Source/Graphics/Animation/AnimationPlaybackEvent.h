#pragma once

#include <cstdint>
#include <string>

enum class AnimationEventRepeat { Once, EachLoop };

/// 共有クリップを変更せず、再生側の設定で編集できるイベント位置。
struct AnimationEventMarker
{
    double ClipRatio = 0.0;
    std::string Name;
    AnimationEventRepeat Repeat = AnimationEventRepeat::Once;
};

using AnimationPlaybackId = std::uint64_t;

enum class AnimationPlaybackEventKind { Marker, Finished };

/// 再生は通知だけを作る。意味と実行可否は受け取った動作が決める。
struct AnimationPlaybackEvent
{
    AnimationPlaybackId PlaybackId = 0;
    AnimationPlaybackEventKind Kind = AnimationPlaybackEventKind::Marker;
    std::string Name;
};
