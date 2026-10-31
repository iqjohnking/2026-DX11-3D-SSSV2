#pragma once

#include <string>
#include "Object/Character/Lucian/Data/LucianCharacterData.h"
#include "Object/Character/Lucian/Animation/LucianAnimationDefinition.h"

// Lucian の設定ファイルを読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace LucianDataLoader
{
    constexpr const char* kCharacterPath = "assets/settings/lucian.json";
    constexpr const char* kAnimationPath = "assets/animation_settings/lucian_animations.json";

    bool ValidateEventResources(const LucianActionSettingsSet& actions, std::string& error);
    bool LoadCharacter(LucianCharacterData& outData, std::string& error);
    bool LoadAnimations(LucianAnimationDefinitionSet& outAnimations, std::string& error);
#if defined(_DEBUG)
    // 元の文書を検証し、担当する項目だけを書き換える。失敗時は元ファイルを保持する。
    bool SaveActions(const LucianActionSettingsSet& actions, std::string& error);
    bool SaveAnimations(const LucianAnimationDefinitionSet& animations, std::string& error);
#endif
}
