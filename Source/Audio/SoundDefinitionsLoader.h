#pragma once

#include <string>
#include <vector>
#include "Audio/SoundDefinition.h"

/// 音の名前、WAV 候補、共通の再生設定を sounds.json から読む。
namespace SoundDefinitionsLoader
{
    /// 全項目の検証に成功した場合だけ outDefinitions を置き換える。
    bool Load(std::vector<SoundDefinition>& outDefinitions, std::string& error);
}
