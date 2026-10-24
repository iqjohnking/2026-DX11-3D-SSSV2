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

// 3D ロックオンの距離と、対象を切り替える時の相機速度。
struct LucianLockOnSettings
{
    float AcquireDistance = 0.0f;
    float ReleaseDistance = 0.0f;
    float LockLookSpeed = 0.0f;
    float UnlockLookSpeed = 0.0f;
};

// Just の球半径は Body の半径に倍率を掛ける。表示位置は画面高さに対する比率。
struct LucianJustEvadeSettings
{
    float RadiusScale = 1.0f;
    float MessageSeconds = 0.0f;
    float MessageFontSize = 0.0f;
    float MessageTopRatio = 0.0f;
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
    LucianLockOnSettings LockOn{};
    LucianJustEvadeSettings JustEvade{};
    LucianActionSettingsSet Actions{};
};

// Lucian の資料檔を読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace LucianDataLoader
{
    constexpr const char* kCharacterPath = "assets/settings/lucian.json";
    constexpr const char* kAnimationPath = "assets/anim/lucian_animations.json";

    bool LoadCharacter(LucianCharacterData& outData, std::string& error);
    bool LoadAnimations(LucianAnimationDefinitionSet& outAnimations, std::string& error);
#if defined(_DEBUG)
    // 元の文書を検証し、担当する項目だけを書き換える。失敗時は元ファイルを保持する。
    bool SaveActions(const LucianActionSettingsSet& actions, std::string& error);
    bool SaveAnimations(const LucianAnimationDefinitionSet& animations, std::string& error);
#endif
}
