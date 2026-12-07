#pragma once

#include "Camera/GameplayCameraSettings.h"
#include "Object/Character/CharacterMovementComponent.h"
#include "Object/Character/Lucian/LucianLockOn.h"
#include "Graphics/Animation/BoneSpringChain.h"
#include "Graphics/Animation/SkirtCloth.h"
#include "Graphics/Animation/FootIK.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/Character/Lucian/Equipment/LucianDrone.h"
#include "Object/Character/Lucian/Equipment/LucianAfterimages.h"
#include "Object/Character/Lucian/Equipment/LucianSwordSlashes.h"
#include "Object/Character/Lucian/Equipment/LucianSword.h"

// スカートの布、骨のばね、脚の衝突。半径はモデル空間、余白は肌から離す距離。
struct LucianSkirtSettings
{
    float ThighRadius = 0.0f;
    // 骨は布の内側にあるので、ばねでは太ももを細く扱う。
    float SpringThighRadius = 0.0f;
    float CalfRadius = 0.0f;
    float LegMargin = 0.0f;
    float SpringCalfRadius = 0.0f;
    float SpringLegMargin = 0.0f;
    SkirtClothSettings Cloth{};
    BoneSpringSettings Spring{};
};

// Just の球半径は Body の半径に倍率を掛ける。
struct LucianJustEvadeSettings
{
    float RadiusScale = 1.0f;
    float MessageSeconds = 0.0f;
    bool IsEvadedAttackIgnored = false;
    float PostInvincibilitySeconds = 0.0f;
    float SlowTimeScale = 1.0f;
    float SlowSeconds = 0.0f;
};

// 空中重攻撃の着地爆発。足元の高さから Height まで上がる円柱で、中心は主役の前方 ForwardOffset。
struct LucianAirHeavyShockwaveSettings
{
    float ForwardOffset = 0.0f;
    float Radius = 0.0f;
    float Height = 0.0f;
    AttackSettings Attack;
};

// 無人機を掴んだときの体の傾き。速度の変化に合わせて傾ける。
struct LucianDroneHoldSwaySettings
{
    float MaxDegrees = 0.0f;
    float DegreesPerSpeed = 0.0f;
    float RatePerSecond = 0.0f;
};

struct LucianRunLeanSettings
{
    bool operator==(const LucianRunLeanSettings&) const = default;

    float MinSpeed = 0.0f;
    float TurnDeadZoneDegreesPerSecond = 0.0f;
    float DegreesPerLateralAcceleration = 0.0f;
    float MaxDegrees = 0.0f;
    float LeanRatePerSecond = 0.0f;
    float ReturnRatePerSecond = 0.0f;
    float HipsShare = 0.0f;
};

// 死亡演出の淡化開始位置と、粒子の発射位置。
struct LucianDeathSettings
{
    float FadeStartRatio = 1.0f;
    float EmissionSeconds = 0.0f;
    float EmissionInterval = 0.0f;
    std::string Effect;
    DirectX::SimpleMath::Vector3 EffectOffset{};
};

// 接地の種類ごとに使う単発エフェクト。空の項目は発射しない。
struct LucianFootContactEffectSettings
{
    std::string Jog;
    std::string Run;
    std::string Landing;
    std::string Dash;
    float DashSpacing = 0.0f;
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
    LucianDroneHoldSwaySettings DroneHoldSway{};
    LucianRunLeanSettings RunLean{};
    BoneSpringSettings EarSpring{};
    LucianLockOnSettings LockOn{};
    CameraLockFramingSettings LockFraming{};
    LucianJustEvadeSettings JustEvade{};
    LucianAirHeavyShockwaveSettings AirHeavyShockwave{};
    LucianSwordSlashSettings SwordSlashes{};
    LucianAfterimageSettings Afterimage{};
    LucianDeathSettings Death{};
    LucianFootContactEffectSettings FootContactEffects{};
    LucianActionSettingsSet ActionSettings{};
};
