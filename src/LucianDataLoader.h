#pragma once

#include <string>
#include "CharacterMovementComponent.h"
#include "FootIK.h"
#include "LucianActionSettings.h"
#include "LucianAnimationDefinition.h"
#include "LucianDrone.h"
#include "LucianSword.h"
#include "SkirtCloth.h"

// スカートの布と脚の衝突。半径はモデル空間、余白は布を肌から離す距離。
struct LucianSkirtSettings
{
    float ThighRadius = 0.0f;
    float CalfRadius = 0.0f;
    float LegMargin = 0.0f;
    SkirtClothSettings Cloth{};
};

// assets/settings/lucian.json から読み込む Lucian の調整値一式。
struct LucianCharacterData
{
    int MaxHealth = 1;
    // 重力だけを使う。ジャンプ初速は Actions.JumpStart から渡す。
    CharacterMovementComponent::Settings Movement{};
    FootIK::Settings FootIK{};
    LucianSkirtSettings Skirt{};
    LucianSwordSettings Sword{};
    LucianDroneSettings Drone{};
    LucianActionSettingsSet Actions{};
};

// Lucian の資料檔を読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace LucianDataLoader
{
    constexpr const char* kCharacterPath = "assets/settings/lucian.json";
    constexpr const char* kAnimationPath = "assets/anim/lucian_animations.json";

    bool LoadCharacter(LucianCharacterData& outData, std::string& error);
    bool LoadAnimations(LucianAnimationDefinitionSet& outAnimations, std::string& error);
}
