#pragma once

#include "Object/Character/CharacterMovementComponent.h"
#include "Camera/GameplayCameraSettings.h"
#include "Graphics/Animation/FootIK.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/Character/Lucian/Equipment/LucianDrone.h"
#include "Object/Character/Lucian/Equipment/LucianSword.h"
#include "Graphics/Animation/SkirtCloth.h"

// スカートの布と脚の衝突。半径はモデル空間、余白は布を肌から離す距離。
struct LucianSkirtSettings
{
    float ThighRadius = 0.0f;
    float CalfRadius = 0.0f;
    float LegMargin = 0.0f;
    SkirtClothSettings Cloth{};
};

// 3D ロックオンの距離と、対象を切り替える時のカメラ速度。
struct LucianLockOnSettings
{
    float AcquireDistance = 0.0f;
    float ReleaseDistance = 0.0f;
    float SwitchStickDeadZone = 0.0f;
    CameraLockFramingSettings CameraFraming{};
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
    LucianActionSettingsSet ActionSettings{};
};
