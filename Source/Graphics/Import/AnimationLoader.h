#pragma once

#include <optional>
#include "Graphics/Animation/AnimationClip.h"
#include "Graphics/Model/SkinnedModelData.h"

/// GPU を使用せず、V1 と同じ左手系・骨名対応でモデルとキーを読み込む。
namespace AnimationLoader
{
std::optional<SkinnedModelData> LoadModel(const std::string& filename, std::string& error);
std::optional<AnimationClip> LoadClip(
    const std::string& filename,
    const Skeleton& skeleton,
    std::string& error,
    const std::string& animationName = {});
}
