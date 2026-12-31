#pragma once

#include <string>
#include "Object/Character/Lucian/Data/LucianCharacterData.h"
#include "Object/Character/Lucian/Animation/LucianAnimationDefinition.h"

/// Lucian の設定を読み込む。失敗時は false と理由を返し、出力を変更しない。
namespace LucianDataLoader
{
    constexpr const char* kCharacterPath = "assets/settings/lucian.json";
    constexpr const char* kAnimationDefinitionPath = "assets/settings/lucian_animations.json";

    bool ValidateEventResources(const LucianActionSettingsSet& actionSettingsSet, std::string& error);
    bool LoadCharacter(LucianCharacterData& outData, std::string& error);
    bool LoadAnimationDefinitions(LucianAnimationDefinitionSet& outAnimationDefinitions, std::string& error);
#if defined(_DEBUG)
    /// 元の文書を検証し、担当する項目だけを書き換える。失敗時は元ファイルを保持する。
    bool SaveDroneBulletCameraInteraction(const CameraInteractionSettings& settings, std::string& error);
    bool SaveJustEvadeSettings(const LucianJustEvadeSettings& evade, const LucianAfterimageSettings& settings, std::string& error);
    bool SaveSecondaryMotionSettings(const LucianSkirtSettings& skirt, const BoneSpringSettings& earSpring,
        const LucianRunLeanSettings& runLean, const LucianDroneHoldSwaySettings& droneHoldSway, std::string& error);
    bool SaveCombatSettings(const LucianCharacterData& data, std::string& error);
    bool SaveActionSettings(const LucianActionSettingsSet& actionSettingsSet, std::string& error);
    bool SaveAnimationDefinitions(const LucianAnimationDefinitionSet& animationDefinitions, std::string& error);
#endif
}
