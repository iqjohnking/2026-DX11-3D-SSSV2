#include "Object/Character/Lucian/Data/LucianDataLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Audio/SoundDefinitionsLoader.h"
#include "Camera/CameraInteractionSettingsLoader.h"

#include "Collision/AttackSettingsLoader.h"

#include "File/JsonData.h"

#include "Graphics/Particles/ParticleEffectLoader.h"

#include "Object/Character/CharacterMovementSettingsLoader.h"
#include "Camera/CameraShotSettingsLoader.h"
#include "Object/Character/Lucian/Action/LucianActionSettingsLoader.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"
#include "Object/Character/Lucian/Effects/LucianSwordTrail.h"
#if defined(_DEBUG)
#include "File/JsonFile.h"

#include "File/AssetPath.h"
#endif

// ===== 読み込み =====
namespace
{
    using Json = nlohmann::json;
    // lucian_animations.json の形式。2 で混合時間を遷移設定へ移した。
    constexpr int kFormatVersion = 3;
    constexpr int kCharacterFormatVersion = 14;
    constexpr int kAirCounterFormatVersion = 13;
    constexpr int kGroundCounterFormatVersion = 12;
    constexpr int kFootstepLegacyFormatVersion = 11;
    constexpr int kLegacyCharacterFormatVersion = 10;

    using LucianActionTable::kActionSettings;
    using LucianActionTable::kAnimations;

    // ----- 部品ごとの読み取り -----

    BoneSpringSettings DecodeBoneSpring(const Json& object, const std::string& context)
    {
        BoneSpringSettings settings;
        JsonData::CheckKeys(object, {"stiffness", "dampingRatePerSecond", "inertia", "maxDegrees"}, true, context);
        JsonData::ReadPositive(object, "stiffness", settings.Stiffness, context);
        JsonData::ReadNonNegative(object, "dampingRatePerSecond", settings.DampingRatePerSecond, context);
        JsonData::ReadNonNegative(object, "inertia", settings.Inertia, context);
        JsonData::ReadPositive(object, "maxDegrees", settings.MaxDegrees, context);
        if (settings.MaxDegrees >= 90.0f)
        {
            JsonData::Fail(context + ".maxDegrees", "must be less than 90.");
        }
        return settings;
    }

    LucianPhantomSwordSettings DecodePhantomSwords(const Json& slashes, const std::string& slashesContext)
    {
        JsonData::CheckKeys(slashes, {"count", "minRadius", "maxRadius", "minHeight", "maxHeight", "minSeconds", "maxSeconds", "arcDegrees", "patterns"}, true, slashesContext);
        LucianPhantomSwordSettings slashSettings;
        JsonData::Read(slashes, "count", slashSettings.Count, slashesContext);
        JsonData::ReadPositive(slashes, "minRadius", slashSettings.MinRadius, slashesContext);
        JsonData::ReadPositive(slashes, "maxRadius", slashSettings.MaxRadius, slashesContext);
        JsonData::Read(slashes, "minHeight", slashSettings.MinHeight, slashesContext);
        JsonData::Read(slashes, "maxHeight", slashSettings.MaxHeight, slashesContext);
        JsonData::ReadPositive(slashes, "minSeconds", slashSettings.MinSeconds, slashesContext);
        JsonData::ReadPositive(slashes, "maxSeconds", slashSettings.MaxSeconds, slashesContext);
        JsonData::Read(slashes, "arcDegrees", slashSettings.ArcDegrees, slashesContext);
        // 軌跡の 0 番は本体の剣が使うので、分身は残りの本数まで。
        const int maxSlashCount = static_cast<int>(LucianSwordTrail::kMaxSegments) - 1;
        if (slashSettings.Count < 1 || slashSettings.Count > maxSlashCount)
        {
            JsonData::Fail(slashesContext + ".count", "must be 1 to " + std::to_string(maxSlashCount) + ".");
        }
        if (slashSettings.MaxRadius < slashSettings.MinRadius || slashSettings.MaxHeight < slashSettings.MinHeight ||
            slashSettings.MaxSeconds < slashSettings.MinSeconds)
        {
            JsonData::Fail(slashesContext, "maxRadius, maxHeight and maxSeconds must be at least their minimums.");
        }
        const Json& patterns = slashes.at("patterns");
        if (!patterns.is_array() || patterns.empty())
        {
            JsonData::Fail(slashesContext + ".patterns", "must be a nonempty array.");
        }
        for (std::size_t index = 0; index < patterns.size(); ++index)
        {
            const std::string patternContext = slashesContext + ".patterns[" + std::to_string(index) + "]";
            const Json& pattern = patterns[index];
            JsonData::CheckKeys(pattern, {"startRotationDegrees", "endRotationDegrees"}, true, patternContext);
            LucianPhantomSwordDefinition definition;
            JsonData::Read(pattern, "startRotationDegrees", definition.StartRotationDegrees, patternContext);
            JsonData::Read(pattern, "endRotationDegrees", definition.EndRotationDegrees, patternContext);
            slashSettings.Patterns.push_back(definition);
        }
        return slashSettings;
    }

    void ReadAnimationDefinition(const Json& object, LucianAnimationDefinition& animationDefinition, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"animationFile", "mirrorAnimationFile", "loop", "footIKEnabled",
            "footIKMinContactRange", "modelYawOffsetDegrees"}, isAllRequired, context);
        JsonData::Read(object, "animationFile", animationDefinition.AnimationFile, context);
        JsonData::Read(object, "mirrorAnimationFile", animationDefinition.MirrorAnimationFile, context);
        JsonData::Read(object, "loop", animationDefinition.IsLooping, context);
        JsonData::Read(object, "footIKEnabled", animationDefinition.IsFootIKEnabled, context);
        JsonData::Read(object, "footIKMinContactRange", animationDefinition.FootIKMinContactRange, context);
        JsonData::Read(object, "modelYawOffsetDegrees", animationDefinition.ModelYawOffsetDegrees, context);
    }

    void ReadFootIK(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string footContext = context + ".footIK";
        const Json& foot = JsonData::Object(document, "footIK", context);
        JsonData::CheckKeys(foot, {"searchUp", "contactRange", "soleOffset", "positionWeight",
            "rotationWeight", "maxPelvisDrop", "pelvisDropRatePerSecond"}, true, footContext);
        JsonData::Read(foot, "searchUp", data.FootIK.SearchUp, footContext);
        JsonData::Read(foot, "contactRange", data.FootIK.ContactRange, footContext);
        JsonData::Read(foot, "soleOffset", data.FootIK.SoleOffset, footContext);
        JsonData::Read(foot, "positionWeight", data.FootIK.PositionWeight, footContext);
        JsonData::Read(foot, "rotationWeight", data.FootIK.RotationWeight, footContext);
        JsonData::Read(foot, "maxPelvisDrop", data.FootIK.MaxPelvisDrop, footContext);
        JsonData::Read(foot, "pelvisDropRatePerSecond", data.FootIK.PelvisDropRatePerSecond, footContext);
        // 範囲は FootIK::Settings の判定を共用する。
        const auto requireFoot = [&footContext](bool isValid, const char* key, const char* message)
        {
            if (!isValid)
            {
                JsonData::Fail(footContext + "." + key, message);
            }
        };
        const FootIK::Settings& footIK = data.FootIK;
        requireFoot(FootIK::Settings::IsValidDistance(footIK.SearchUp), "searchUp", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.ContactRange), "contactRange", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidOffset(footIK.SoleOffset), "soleOffset", "must be finite.");
        requireFoot(FootIK::Settings::IsValidWeight(footIK.PositionWeight), "positionWeight",
            "must be between 0 and 1.");
        requireFoot(FootIK::Settings::IsValidWeight(footIK.RotationWeight), "rotationWeight",
            "must be between 0 and 1.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.MaxPelvisDrop), "maxPelvisDrop", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.PelvisDropRatePerSecond), "pelvisDropRatePerSecond",
            "must not be negative.");
        if (!footIK.IsValid())
        {
            JsonData::Fail(footContext, "contains values outside the allowed ranges.");
        }
    }

    void ReadSkirt(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string skirtContext = context + ".skirt";
        const Json& skirt = JsonData::Object(document, "skirt", context);
        JsonData::CheckKeys(skirt, {"thighRadius", "springThighRadius", "calfRadius", "legMargin", "springCalfRadius", "springLegMargin", "followStrength", "damping", "gravity",
            "edgeStiffness", "maxDisplacement", "maxSpeed", "resetDistance", "spring"}, true, skirtContext);
        JsonData::Read(skirt, "thighRadius", data.Skirt.ThighRadius, skirtContext);
        JsonData::Read(skirt, "springThighRadius", data.Skirt.SpringThighRadius, skirtContext);
        JsonData::Read(skirt, "calfRadius", data.Skirt.CalfRadius, skirtContext);
        JsonData::Read(skirt, "legMargin", data.Skirt.LegMargin, skirtContext);
        JsonData::Read(skirt, "springCalfRadius", data.Skirt.SpringCalfRadius, skirtContext);
        JsonData::Read(skirt, "springLegMargin", data.Skirt.SpringLegMargin, skirtContext);
        if (data.Skirt.ThighRadius <= 0.0f || data.Skirt.SpringThighRadius <= 0.0f || data.Skirt.CalfRadius <= 0.0f ||
            data.Skirt.SpringCalfRadius <= 0.0f || data.Skirt.LegMargin < 0.0f || data.Skirt.SpringLegMargin < 0.0f)
        {
            JsonData::Fail(skirtContext, "radii must be positive and the margin must not be negative.");
        }
        SkirtClothSettings& cloth = data.Skirt.Cloth;
        JsonData::Read(skirt, "followStrength", cloth.FollowStrength, skirtContext);
        JsonData::Read(skirt, "damping", cloth.Damping, skirtContext);
        JsonData::Read(skirt, "gravity", cloth.Gravity, skirtContext);
        JsonData::Read(skirt, "edgeStiffness", cloth.EdgeStiffness, skirtContext);
        JsonData::Read(skirt, "maxDisplacement", cloth.MaxDisplacement, skirtContext);
        JsonData::Read(skirt, "maxSpeed", cloth.MaxSpeed, skirtContext);
        JsonData::Read(skirt, "resetDistance", cloth.ResetDistance, skirtContext);
        data.Skirt.Spring = DecodeBoneSpring(JsonData::Object(skirt, "spring", skirtContext), skirtContext + ".spring");
    }

    // 空なら表示しない。名前があるときは一回だけ発射する効果に限る。
    void ReadBurstEffectName(const Json& object, const char* key, std::string& effectName, const std::string& context)
    {
        JsonData::Read(object, key, effectName, context);
        if (effectName.empty()) return;

        ParticleEffectData effect;
        std::string effectError;
        if (!ParticleEffectLoader::Load(effectName, effect, effectError))
        {
            JsonData::Fail(context + "." + key, effectError);
        }
        if (effect.IsLooping)
        {
            JsonData::Fail(context + "." + key, "must be a burst effect.");
        }
    }

    // ----- 剣と子機 -----

    void ReadSwordSocket(const Json& sword, const char* key, LucianSwordSocket& socket, const std::string& swordContext)
    {
        const std::string socketContext = swordContext + "." + key;
        const Json& object = JsonData::Object(sword, key, swordContext);
        JsonData::CheckKeys(object, {"bone", "position", "rotationDegrees"}, true, socketContext);
        JsonData::Read(object, "bone", socket.Bone, socketContext);
        JsonData::Read(object, "position", socket.Position, socketContext);
        JsonData::Read(object, "rotationDegrees", socket.RotationDegrees, socketContext);
        if (socket.Bone.empty())
        {
            JsonData::Fail(socketContext + ".bone", "must not be empty.");
        }
    }

    void ReadSword(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string swordContext = context + ".sword";
        const Json& sword = JsonData::Object(document, "sword", context);
        JsonData::CheckKeys(sword, {"handSocket", "backSocket", "backFollowSpeed", "hitEffect", "killHitEffect"}, true, swordContext);
        ReadSwordSocket(sword, "handSocket", data.Sword.HandSocket, swordContext);
        ReadSwordSocket(sword, "backSocket", data.Sword.BackSocket, swordContext);
        JsonData::Read(sword, "backFollowSpeed", data.Sword.BackFollowSpeed, swordContext);
        ReadBurstEffectName(sword, "hitEffect", data.Sword.HitEffect, swordContext);
        ReadBurstEffectName(sword, "killHitEffect", data.Sword.KillHitEffect, swordContext);
    }

    void ReadDroneShooting(const Json& drone, LucianDroneShootingSettings& settings, const std::string& droneContext)
    {
        const std::string shootingContext = droneContext + ".shooting";
        Json shooting = JsonData::Object(drone, "shooting", droneContext);
        if (!shooting.contains("bulletStyle"))
        {
            shooting["bulletStyle"] = "";
        }
        JsonData::CheckKeys(shooting, {"bulletStyle", "intervalSeconds", "bulletSpeed", "bulletLifetimeSeconds",
            "bulletRadius", "aimRayDistance", "aimPitchThresholdDegrees", "aimTransitionSeconds", "muzzleOffset", "bulletDiffuse", "bulletEmission", "attack", "cameraInteraction", "hitEffect", "muzzleEffect"},
            true, shootingContext);
        JsonData::Read(shooting, "bulletStyle", settings.BulletStyle, shootingContext);
        ReadBurstEffectName(shooting, "hitEffect", settings.HitEffect, shootingContext);
        ReadBurstEffectName(shooting, "muzzleEffect", settings.MuzzleEffect, shootingContext);
        const std::string cameraContext = shootingContext + ".cameraInteraction";
        Json cameraInteraction = JsonData::Object(shooting, "cameraInteraction", shootingContext);
        JsonData::CheckKeys(cameraInteraction, {"nearFadeEnabled", "farFadeEnabled", "nearFadeEnd", "nearFadeStart", "farFadeStart", "farFadeEnd"}, false, cameraContext);
        // 子弾はカメラを押さず、遮蔽判定にも使わない。
        cameraInteraction["collisionEnabled"] = false;
        cameraInteraction["occlusionFadeEnabled"] = false;
        CameraInteractionSettingsLoader::Read(cameraInteraction, settings.CameraInteraction, cameraContext);
        JsonData::Read(shooting, "intervalSeconds", settings.IntervalSeconds, shootingContext);
        JsonData::Read(shooting, "bulletSpeed", settings.BulletSpeed, shootingContext);
        JsonData::Read(shooting, "bulletLifetimeSeconds", settings.BulletLifetimeSeconds, shootingContext);
        JsonData::Read(shooting, "bulletRadius", settings.BulletRadius, shootingContext);
        JsonData::Read(shooting, "aimRayDistance", settings.AimRayDistance, shootingContext);
        JsonData::Read(shooting, "aimPitchThresholdDegrees", settings.AimPitchThresholdDegrees, shootingContext);
        JsonData::Read(shooting, "aimTransitionSeconds", settings.AimTransitionSeconds, shootingContext);
        JsonData::Read(shooting, "muzzleOffset", settings.MuzzleOffset, shootingContext);
        JsonData::Read(shooting, "bulletDiffuse", settings.BulletDiffuse, shootingContext);
        JsonData::Read(shooting, "bulletEmission", settings.BulletEmission, shootingContext);
        if (settings.IntervalSeconds <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".intervalSeconds", "must be positive.");
        }
        if (settings.BulletSpeed <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".bulletSpeed", "must be positive.");
        }
        if (settings.BulletLifetimeSeconds <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".bulletLifetimeSeconds", "must be positive.");
        }
        if (settings.BulletRadius <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".bulletRadius", "must be positive.");
        }
        if (settings.AimRayDistance <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".aimRayDistance", "must be positive.");
        }
        if (!(settings.AimPitchThresholdDegrees > -90.0f && settings.AimPitchThresholdDegrees < 90.0f))
        {
            JsonData::Fail(shootingContext + ".aimPitchThresholdDegrees", "must be between -90 and 90.");
        }
        if (!(settings.AimTransitionSeconds > 0.0f))
        {
            JsonData::Fail(shootingContext + ".aimTransitionSeconds", "must be positive.");
        }
        if (JsonData::HasNegativeComponent(settings.BulletDiffuse))
        {
            JsonData::Fail(shootingContext + ".bulletDiffuse", "must not be negative.");
        }
        if (JsonData::HasNegativeComponent(settings.BulletEmission))
        {
            JsonData::Fail(shootingContext + ".bulletEmission", "must not be negative.");
        }
        AttackSettingsLoader::Read(JsonData::Object(shooting, "attack", shootingContext), settings.Attack, true, shootingContext + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Ranged)
        {
            JsonData::Fail(shootingContext + ".attack", "must be valid with type Ranged.");
        }
    }

    void ReadDrone(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string droneContext = context + ".drone";
        Json drone = JsonData::Object(document, "drone", context);
        // 旧データに追いつき距離がなければ、機能を無効のままにする。
        JsonData::ReadNonNegative(drone, "catchUpDistance", data.Drone.CatchUpDistance, droneContext);
        drone.erase("catchUpDistance");
        JsonData::CheckKeys(drone, {"offset", "followSpeed", "followLead", "fireOffset", "fireFollowSpeed", "rotationSpeed", "sideSwitchCooldownSeconds", "sideSwitchMargin", "hoverAmplitude", "hoverFrequency", "aimCameraFollowEnabled", "aimCameraFollowSpeed", "displayDiameter", "orbitDistance2D", "orbitHeight2D", "orbitAngularSpeed2D", "aimDeadZone2D",
            "grabSpeed", "grabDistance", "handOffset", "shooting"}, true, droneContext);
        JsonData::Read(drone, "offset", data.Drone.Offset, droneContext);
        JsonData::Read(drone, "followSpeed", data.Drone.FollowSpeed, droneContext);
        if (data.Drone.FollowSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".followSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "followLead", data.Drone.FollowLead, droneContext);
        if (!(data.Drone.FollowLead >= 0.0f && data.Drone.FollowLead <= 1.0f))
        {
            JsonData::Fail(droneContext + ".followLead", "must be between 0 and 1.");
        }
        JsonData::Read(drone, "fireOffset", data.Drone.FireOffset, droneContext);
        JsonData::Read(drone, "fireFollowSpeed", data.Drone.FireFollowSpeed, droneContext);
        if (data.Drone.FireFollowSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".fireFollowSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "rotationSpeed", data.Drone.RotationSpeed, droneContext);
        if (data.Drone.RotationSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".rotationSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "sideSwitchCooldownSeconds", data.Drone.SideSwitchCooldownSeconds, droneContext);
        if (data.Drone.SideSwitchCooldownSeconds < 0.0f)
        {
            JsonData::Fail(droneContext + ".sideSwitchCooldownSeconds", "must not be negative.");
        }
        JsonData::ReadNonNegative(drone, "sideSwitchMargin", data.Drone.SideSwitchMargin, droneContext);
        JsonData::Read(drone, "hoverAmplitude", data.Drone.HoverAmplitude, droneContext);
        if (data.Drone.HoverAmplitude < 0.0f)
        {
            JsonData::Fail(droneContext + ".hoverAmplitude", "must not be negative.");
        }
        JsonData::Read(drone, "hoverFrequency", data.Drone.HoverFrequency, droneContext);
        if (data.Drone.HoverFrequency < 0.0f)
        {
            JsonData::Fail(droneContext + ".hoverFrequency", "must not be negative.");
        }
        JsonData::Read(drone, "aimCameraFollowEnabled", data.Drone.IsAimCameraFollowEnabled, droneContext);
        JsonData::Read(drone, "aimCameraFollowSpeed", data.Drone.AimCameraFollowSpeed, droneContext);
        if (data.Drone.AimCameraFollowSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".aimCameraFollowSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "displayDiameter", data.Drone.DisplayDiameter, droneContext);
        if (data.Drone.DisplayDiameter <= 0.0f)
        {
            JsonData::Fail(droneContext + ".displayDiameter", "must be positive.");
        }
        JsonData::Read(drone, "orbitDistance2D", data.Drone.OrbitDistance2D, droneContext);
        JsonData::Read(drone, "orbitHeight2D", data.Drone.OrbitHeight2D, droneContext);
        JsonData::Read(drone, "orbitAngularSpeed2D", data.Drone.OrbitAngularSpeed2D, droneContext);
        if (data.Drone.OrbitAngularSpeed2D <= 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitAngularSpeed2D", "must be positive.");
        }
        JsonData::ReadPositive(drone, "aimDeadZone2D", data.Drone.AimDeadZone2D, droneContext);
        if (data.Drone.AimDeadZone2D > 1.0f)
        {
            JsonData::Fail(droneContext + ".aimDeadZone2D", "must not exceed 1.");
        }
        JsonData::Read(drone, "grabSpeed", data.Drone.GrabSpeed, droneContext);
        JsonData::Read(drone, "grabDistance", data.Drone.GrabDistance, droneContext);
        JsonData::Read(drone, "handOffset", data.Drone.HandOffset, droneContext);
        if (data.Drone.GrabSpeed <= 0.0f)
        {
            JsonData::Fail(droneContext + ".grabSpeed", "must be positive.");
        }
        if (data.Drone.GrabDistance < 0.0f)
        {
            JsonData::Fail(droneContext + ".grabDistance", "must not be negative.");
        }
        if (data.Drone.OrbitDistance2D <= 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitDistance2D", "must be positive.");
        }
        if (data.Drone.OrbitHeight2D < 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitHeight2D", "must not be negative.");
        }
        ReadDroneShooting(drone, data.Drone.Shooting, droneContext);
    }

    // ----- 体の揺れと傾き -----

    void ReadDroneHoldSway(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string swayContext = context + ".droneHoldSway";
        const Json& sway = JsonData::Object(document, "droneHoldSway", context);
        JsonData::CheckKeys(sway, {"maxDegrees", "degreesPerSpeed", "ratePerSecond"}, true, swayContext);
        JsonData::ReadNonNegative(sway, "maxDegrees", data.DroneHoldSway.MaxDegrees, swayContext);
        JsonData::ReadNonNegative(sway, "degreesPerSpeed", data.DroneHoldSway.DegreesPerSpeed, swayContext);
        JsonData::ReadPositive(sway, "ratePerSecond", data.DroneHoldSway.RatePerSecond, swayContext);
        if (data.DroneHoldSway.MaxDegrees >= 90.0f)
        {
            JsonData::Fail(swayContext + ".maxDegrees", "must be less than 90.");
        }
    }

    void ReadRunLean(const Json& document, LucianRunLeanSettings& settings, const std::string& context)
    {
        const std::string leanContext = context + ".runLean";
        const Json& lean = JsonData::Object(document, "runLean", context);
        JsonData::CheckKeys(lean, {"minSpeed", "turnDeadZoneDegreesPerSecond", "degreesPerLateralAcceleration",
            "maxDegrees", "leanRatePerSecond", "returnRatePerSecond", "hipsShare"}, false, leanContext);
        JsonData::ReadNonNegative(lean, "minSpeed", settings.MinSpeed, leanContext);
        JsonData::ReadNonNegative(lean, "turnDeadZoneDegreesPerSecond", settings.TurnDeadZoneDegreesPerSecond, leanContext);
        JsonData::ReadNonNegative(lean, "degreesPerLateralAcceleration", settings.DegreesPerLateralAcceleration, leanContext);
        JsonData::ReadNonNegative(lean, "maxDegrees", settings.MaxDegrees, leanContext);
        JsonData::ReadPositive(lean, "leanRatePerSecond", settings.LeanRatePerSecond, leanContext);
        JsonData::ReadPositive(lean, "returnRatePerSecond", settings.ReturnRatePerSecond, leanContext);
        if (lean.contains("hipsShare"))
        {
            JsonData::ReadNonNegative(lean, "hipsShare", settings.HipsShare, leanContext);
            if (settings.HipsShare > 1.0f)
            {
                JsonData::Fail(leanContext + ".hipsShare", "must be between 0 and 1.");
            }
        }
        if (settings.MaxDegrees >= 90.0f)
        {
            JsonData::Fail(leanContext + ".maxDegrees", "must be less than 90.");
        }
    }

    // ----- ジャスト回避・衝撃波・残像 -----

    void ReadJustEvade(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string justContext = context + ".justEvade";
        const Json& just = JsonData::Object(document, "justEvade", context);
        JsonData::CheckKeys(just, {"radiusScale", "messageSeconds", "slowTimeScale", "slowSeconds", "postInvincibilitySeconds", "ignoreEvadedAttack"}, false, justContext);
        for (const char* key : {"radiusScale", "messageSeconds", "slowTimeScale", "slowSeconds"})
        {
            if (!just.contains(key))
            {
                JsonData::Fail(justContext + "." + key, "is required.");
            }
        }
        JsonData::ReadNonNegative(just, "postInvincibilitySeconds", data.JustEvade.PostInvincibilitySeconds, justContext);
        JsonData::Read(just, "ignoreEvadedAttack", data.JustEvade.IsEvadedAttackIgnored, justContext);
        JsonData::Read(just, "radiusScale", data.JustEvade.RadiusScale, justContext);
        JsonData::Read(just, "messageSeconds", data.JustEvade.MessageSeconds, justContext);
        JsonData::Read(just, "slowTimeScale", data.JustEvade.SlowTimeScale, justContext);
        JsonData::Read(just, "slowSeconds", data.JustEvade.SlowSeconds, justContext);
        if (data.JustEvade.RadiusScale <= 0.0f)
        {
            JsonData::Fail(justContext + ".radiusScale", "must be positive.");
        }
        if (data.JustEvade.MessageSeconds < 0.0f)
        {
            JsonData::Fail(justContext + ".messageSeconds", "must not be negative.");
        }

        if (data.JustEvade.SlowTimeScale <= 0.0f || data.JustEvade.SlowTimeScale > 1.0f)
        {
            JsonData::Fail(justContext + ".slowTimeScale", "must be greater than 0 and at most 1.");
        }
        if (data.JustEvade.SlowSeconds < 0.0f)
        {
            JsonData::Fail(justContext + ".slowSeconds", "must not be negative.");
        }
    }

    void ReadShockwave(const Json& document, const char* key, LucianShockwaveSettings& settings, const std::string& context)
    {
        const std::string shockwaveContext = context + "." + key;
        const Json& shockwave = JsonData::Object(document, key, context);
        JsonData::CheckKeys(shockwave, {"forwardOffset", "radius", "height", "attack"}, true, shockwaveContext);
        JsonData::ReadNonNegative(shockwave, "forwardOffset", settings.ForwardOffset, shockwaveContext);
        JsonData::ReadPositive(shockwave, "radius", settings.Radius, shockwaveContext);
        JsonData::ReadPositive(shockwave, "height", settings.Height, shockwaveContext);
        AttackSettingsLoader::Read(JsonData::Object(shockwave, "attack", shockwaveContext), settings.Attack, true, shockwaveContext + ".attack");
        if (!settings.Attack.IsValid())
        {
            JsonData::Fail(shockwaveContext + ".attack", "contains values outside the allowed ranges.");
        }
    }

    void ReadAfterimage(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string afterimageContext = context + ".afterimage";
        const Json& afterimage = JsonData::Object(document, "afterimage", context);
        Json fields = afterimage;
        if (fields.contains("curve"))
        {
            const std::string curveContext = afterimageContext + ".curve";
            const Json& curve = JsonData::Object(afterimage, "curve", afterimageContext);
            JsonData::CheckKeys(curve, {"launchTime", "launchDistance", "brakeTime", "brakeDistance"}, true, curveContext);
            DirectX::SimpleMath::Vector2& launch = data.Afterimage.LaunchControl;
            DirectX::SimpleMath::Vector2& brake = data.Afterimage.BrakeControl;
            JsonData::Read(curve, "launchTime", launch.x, curveContext);
            JsonData::Read(curve, "launchDistance", launch.y, curveContext);
            JsonData::Read(curve, "brakeTime", brake.x, curveContext);
            JsonData::Read(curve, "brakeDistance", brake.y, curveContext);
            if (!(0.0f <= launch.x && launch.x <= brake.x && brake.x <= 1.0f))
            {
                JsonData::Fail(curveContext, "launchTime and brakeTime must be ordered within [0, 1].");
            }
            if (!(0.0f <= launch.y && launch.y <= brake.y && brake.y <= 1.0f))
            {
                JsonData::Fail(curveContext, "launchDistance and brakeDistance must be ordered within [0, 1].");
            }
            fields.erase("curve");
        }
        else
        {
            // 曲線を持たない旧データは従来の三次減速を再現する。
            data.Afterimage.LaunchControl = {1.0f / 3.0f, 1.0f};
            data.Afterimage.BrakeControl = {2.0f / 3.0f, 1.0f};
        }
        if (fields.contains("seconds"))
        {
            // 旧形式では全時間を飛行に使っていた。
            JsonData::CheckKeys(fields, {"distance", "seconds", "startAlpha", "bodyColor", "outlineColor", "outlineWidthScale"}, true, afterimageContext);
            JsonData::ReadPositive(fields, "seconds", data.Afterimage.FlightSeconds, afterimageContext);
        }
        else
        {
            JsonData::CheckKeys(fields, {"distance", "flightSeconds", "holdSeconds", "fadeSeconds", "startAlpha", "bodyColor", "outlineColor", "outlineWidthScale"}, true, afterimageContext);
            JsonData::ReadPositive(fields, "flightSeconds", data.Afterimage.FlightSeconds, afterimageContext);
            JsonData::ReadNonNegative(fields, "holdSeconds", data.Afterimage.HoldSeconds, afterimageContext);
            JsonData::ReadNonNegative(fields, "fadeSeconds", data.Afterimage.FadeSeconds, afterimageContext);
        }
        JsonData::ReadPositive(afterimage, "distance", data.Afterimage.Distance, afterimageContext);
        JsonData::ReadPositive(afterimage, "startAlpha", data.Afterimage.StartAlpha, afterimageContext);
        JsonData::Read(afterimage, "bodyColor", data.Afterimage.BodyColor, afterimageContext);
        JsonData::Read(afterimage, "outlineColor", data.Afterimage.OutlineColor, afterimageContext);
        JsonData::ReadPositive(afterimage, "outlineWidthScale", data.Afterimage.OutlineWidthScale, afterimageContext);
        if (data.Afterimage.BodyColor.x < 0.0f || data.Afterimage.BodyColor.y < 0.0f || data.Afterimage.BodyColor.z < 0.0f)
        {
            JsonData::Fail(afterimageContext + ".bodyColor", "must not be negative.");
        }
        if (data.Afterimage.StartAlpha > 1.0f)
        {
            JsonData::Fail(afterimageContext + ".startAlpha", "must be at most 1.");
        }
        if (data.Afterimage.OutlineColor.x < 0.0f || data.Afterimage.OutlineColor.y < 0.0f || data.Afterimage.OutlineColor.z < 0.0f)
        {
            JsonData::Fail(afterimageContext + ".outlineColor", "must not be negative.");
        }
    }

    // ----- ロックと死亡 -----

    void ReadLockFraming(const Json& lockOn, CameraLockFramingSettings& framing, const std::string& lockContext)
    {
        const std::string framingContext = lockContext + ".framing";
        const Json& framingObject = JsonData::Object(lockOn, "framing", lockContext);
        constexpr const char* kFramingKeys[] = {"lockLookSpeed", "unlockLookSpeed", "nearLookDistance", "farLookDistance",
            "armYawSpeed", "armPitchDegrees", "armPitchSpeed", "armPitchHeightScale", "minArmLength", "maxArmLength", "armDistanceScale",
            "armLengthSpeed", "armYawBoostStartDegrees", "armYawBoostRatePerSecond", "lockLookRecenterRatePerSecond"};
        JsonData::CheckKeys(framingObject, kFramingKeys, false, framingContext);
        for (const char* key : kFramingKeys)
        {
            // 旧設定では旋回と視線の補正項目を省略できる。
            const std::string_view name = key;
            if (name == "armYawBoostStartDegrees" || name == "armYawBoostRatePerSecond" || name == "lockLookRecenterRatePerSecond")
            {
                continue;
            }
            if (!framingObject.contains(key))
            {
                JsonData::Fail(framingContext + "." + key, "is required.");
            }
        }
        JsonData::ReadNonNegative(framingObject, "nearLookDistance", framing.NearLookDistance, framingContext);
        JsonData::Read(framingObject, "farLookDistance", framing.FarLookDistance, framingContext);
        if (framing.FarLookDistance <= framing.NearLookDistance)
        {
            JsonData::Fail(framingContext + ".farLookDistance", "must be greater than nearLookDistance.");
        }
        JsonData::ReadPositive(framingObject, "armYawSpeed", framing.ArmYawSpeed, framingContext);
        JsonData::ReadNonNegative(framingObject, "armYawBoostStartDegrees", framing.ArmYawBoostStartDegrees, framingContext);
        if (framing.ArmYawBoostStartDegrees >= 180.0f)
        {
            JsonData::Fail(framingContext + ".armYawBoostStartDegrees", "must be less than 180.");
        }
        JsonData::ReadNonNegative(framingObject, "armYawBoostRatePerSecond", framing.ArmYawBoostRatePerSecond, framingContext);
        JsonData::Read(framingObject, "armPitchDegrees", framing.ArmPitchDegrees, framingContext);
        if (framing.ArmPitchDegrees <= -89.0f || framing.ArmPitchDegrees >= 89.0f)
        {
            JsonData::Fail(framingContext + ".armPitchDegrees", "must be greater than -89 and less than 89.");
        }
        JsonData::ReadPositive(framingObject, "armPitchSpeed", framing.ArmPitchSpeed, framingContext);
        JsonData::ReadNonNegative(framingObject, "armPitchHeightScale", framing.ArmPitchHeightScale, framingContext);
        JsonData::ReadPositive(framingObject, "minArmLength", framing.MinArmLength, framingContext);
        JsonData::Read(framingObject, "maxArmLength", framing.MaxArmLength, framingContext);
        if (framing.MaxArmLength < framing.MinArmLength)
        {
            JsonData::Fail(framingContext + ".maxArmLength", "must be at least minArmLength.");
        }
        JsonData::ReadNonNegative(framingObject, "armDistanceScale", framing.ArmDistanceScale, framingContext);
        JsonData::ReadPositive(framingObject, "armLengthSpeed", framing.ArmLengthSpeed, framingContext);
        JsonData::ReadPositive(framingObject, "lockLookSpeed", framing.LockLookSpeed, framingContext);
        JsonData::ReadNonNegative(framingObject, "lockLookRecenterRatePerSecond", framing.LockLookRecenterRatePerSecond, framingContext);
        JsonData::ReadPositive(framingObject, "unlockLookSpeed", framing.UnlockLookSpeed, framingContext);
    }

    void ReadLockOn(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string lockContext = context + ".lockOn";
        const Json& lockOn = JsonData::Object(document, "lockOn", context);
        JsonData::CheckKeys(lockOn, {"acquireDistance", "releaseDistance", "switchStickDeadZone", "attackAssistDistance", "framing"}, true, lockContext);
        JsonData::Read(lockOn, "acquireDistance", data.LockOn.AcquireDistance, lockContext);
        JsonData::Read(lockOn, "releaseDistance", data.LockOn.ReleaseDistance, lockContext);
        if (data.LockOn.AcquireDistance <= 0.0f)
        {
            JsonData::Fail(lockContext + ".acquireDistance", "must be positive.");
        }
        if (data.LockOn.ReleaseDistance < data.LockOn.AcquireDistance)
        {
            JsonData::Fail(lockContext + ".releaseDistance", "must be at least acquireDistance.");
        }
        JsonData::Read(lockOn, "switchStickDeadZone", data.LockOn.SwitchStickDeadZone, lockContext);
        if (data.LockOn.SwitchStickDeadZone <= 0.0f || data.LockOn.SwitchStickDeadZone >= 1.0f)
        {
            JsonData::Fail(lockContext + ".switchStickDeadZone", "must be greater than 0 and less than 1.");
        }
        JsonData::ReadPositive(lockOn, "attackAssistDistance", data.LockOn.AttackAssistDistance, lockContext);
        ReadLockFraming(lockOn, data.LockFraming, lockContext);
    }

    void ReadDeath(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string deathContext = context + ".death";
        const Json& death = JsonData::Object(document, "death", context);
        JsonData::CheckKeys(death, {"fadeStartRatio", "effect", "effectOffset", "emissionSeconds", "emissionInterval"}, true, deathContext);
        JsonData::ReadPositive(death, "emissionSeconds", data.Death.EmissionSeconds, deathContext);
        JsonData::ReadPositive(death, "emissionInterval", data.Death.EmissionInterval, deathContext);
        JsonData::ReadNonNegative(death, "fadeStartRatio", data.Death.FadeStartRatio, deathContext);
        if (data.Death.FadeStartRatio >= 1.0f)
        {
            JsonData::Fail(deathContext + ".fadeStartRatio", "must be less than 1.");
        }
        JsonData::Read(death, "effect", data.Death.Effect, deathContext);
        JsonData::Read(death, "effectOffset", data.Death.EffectOffset, deathContext);
        ParticleEffectData deathEffect;
        std::string deathError;
        if (!ParticleEffectLoader::Load(data.Death.Effect, deathEffect, deathError))
        {
            JsonData::Fail(deathContext + ".effect", deathError);
        }
        if (deathEffect.IsLooping) JsonData::Fail(deathContext + ".effect", "must be a burst effect.");
    }

    // ----- 全体 -----

    LucianCharacterData DecodeCharacter(Json document)
    {
        const std::string context = LucianDataLoader::kCharacterPath;
        int version = 0;
        JsonData::Read(document, "formatVersion", version, context);
        Json legacyCounter;
        // 旧形式の追加滞空時間は、読み込み時に反撃開始からの時刻に直す。
        if (version == kLegacyCharacterFormatVersion)
        {
            legacyCounter = JsonData::Object(document, "justEvadeAttack", context);
            document.erase("justEvadeAttack");
        }
        else if (version != kFootstepLegacyFormatVersion && version != kGroundCounterFormatVersion && version != kAirCounterFormatVersion)
        {
            JsonData::RequireFormatVersion(document, kCharacterFormatVersion, context);
        }
        // 旧形式には表情がない。無表情のまま読み込む。
        if (version < kAirCounterFormatVersion && !document.contains("expressions"))
        {
            document["expressions"] = Json::object();
        }
        // 旧版に残る運鏡は使わず、全キャラクターが共通ファイルを参照する。
        if (version < kCharacterFormatVersion) document.erase("cameraShots");
        LucianCharacterData data;
        std::string legacyJogDust;
        std::string legacyRunDust;
        // 旧データには接地エフェクトの指定がない。必須の鍵とは別に検証する。
        if (document.contains("footContactEffects"))
        {
            const std::string effectContext = context + ".footContactEffects";
            Json effects = JsonData::Object(document, "footContactEffects", context);
            if (!effects.contains("dashSpacing"))
            {
                effects["dashSpacing"] = data.FootContactEffects.DashSpacing;
            }
            JsonData::ReadNonNegative(effects, "dashSpacing", data.FootContactEffects.DashSpacing, effectContext);
            if (version < kGroundCounterFormatVersion && effects.contains("jog"))
            {
                ReadBurstEffectName(effects, "jog", legacyJogDust, effectContext);
                effects.erase("jog");
            }
            if (version < kGroundCounterFormatVersion && effects.contains("run"))
            {
                ReadBurstEffectName(effects, "run", legacyRunDust, effectContext);
                effects.erase("run");
            }
            JsonData::CheckKeys(effects, {"landing", "dash", "dashSpacing"}, true, effectContext);
            ReadBurstEffectName(effects, "landing", data.FootContactEffects.Landing, effectContext);
            ReadBurstEffectName(effects, "dash", data.FootContactEffects.Dash, effectContext);
            document.erase("footContactEffects");
        }
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "hitInvincibleSeconds", "movement", "footIK", "skirt", "sword", "drone",
            "droneHoldSway", "runLean", "earSpring", "actionDefaults", "phaseDefaults", "actions", "freeTransitions", "expressions", "lockOn", "justEvade", "airHeavyShockwave", "slamShockwave", "afterimage", "phantomSwords", "death"}, true, context);
        JsonData::Read(document, "maxHealth", data.MaxHealth, context);
        if (data.MaxHealth <= 0)
        {
            JsonData::Fail(context + ".maxHealth", "must be positive.");
        }
        JsonData::ReadNonNegative(document, "hitInvincibleSeconds", data.HitInvincibleSeconds, context);
        if (data.HitInvincibleSeconds > 5.0f)
        {
            JsonData::Fail(context + ".hitInvincibleSeconds", "must be 5 or less.");
        }

        CharacterMovementSettingsLoader::Read(JsonData::Object(document, "movement", context), data.Movement, context + ".movement");
        ReadFootIK(document, data, context);
        ReadSkirt(document, data, context);
        ReadSword(document, data, context);
        ReadDrone(document, data, context);
        ReadDroneHoldSway(document, data, context);
        // 以前の設定ファイルでも、走行時の傾きを無効にした状態で読み込める。
        if (document.contains("runLean"))
        {
            ReadRunLean(document, data.RunLean, context);
        }
        const std::string earContext = context + ".earSpring";
        data.EarSpring = DecodeBoneSpring(JsonData::Object(document, "earSpring", context), earContext);
        ReadJustEvade(document, data, context);
        ReadShockwave(document, "airHeavyShockwave", data.AirHeavyShockwave, context);
        ReadShockwave(document, "slamShockwave", data.SlamShockwave, context);
        ReadAfterimage(document, data, context);
        data.PhantomSwords = DecodePhantomSwords(JsonData::Object(document, "phantomSwords", context), context + ".phantomSwords");
        ReadLockOn(document, data, context);
        ReadDeath(document, data, context);
        data.ActionSettings = LucianActionSettingsLoader::Read(document, legacyCounter, version >= kAirCounterFormatVersion, context);
        // 旧形式の足音と砂ぼこりの組を、読み込み時に接地イベントへ移す。
        if (version < kGroundCounterFormatVersion)
        {
            for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
            {
                LucianActionSettings& action = data.ActionSettings.*row.Settings;
                for (LucianActionEventDefinition& event : action.Events)
                {
                    if (!event.Name.starts_with("Sound:Footstep")) continue;
                    event.Name = std::string(kLucianFootstepEventPrefix) + std::string(GetLucianActionEventResourceName(event.Name));
                    if (row.Settings == &LucianActionSettingsSet::Jog)
                    {
                        event.FootstepDust = legacyJogDust;
                    }
                    else if (row.Settings == &LucianActionSettingsSet::Run)
                    {
                        event.FootstepDust = legacyRunDust;
                    }
                }
            }
        }
        std::string eventError;
        if (!LucianDataLoader::ValidateEventResources(data.ActionSettings, eventError))
        {
            JsonData::Fail(context + ".actions", eventError);
        }
        if (data.PhantomSwords.MaxSeconds > data.ActionSettings.JustEvadeAttackLift.InvisibleSeconds)
        {
            JsonData::Fail(context + ".phantomSwords.maxSeconds", "must not exceed actions.JustEvadeAttack.lift.invisibleSeconds.");
        }
        return data;
    }
}

bool LucianDataLoader::LoadCharacter(LucianCharacterData& outData, std::string& error)
{
    error.clear();
    try
    {
        outData = DecodeCharacter(JsonData::LoadAsset(kCharacterPath));
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

namespace
{
    LucianAnimationDefinitionSet DecodeAnimationDefinitions(const Json& document)
    {
        const std::string context = LucianDataLoader::kAnimationDefinitionPath;
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "animations"}, true, context);
        LucianAnimationDefinition defaults;
        ReadAnimationDefinition(JsonData::Object(document, "defaults", context), defaults, true, context + ".defaults");
        const Json& animationsJson = JsonData::Object(document, "animations", context);
        const std::string animationsJsonContext = context + ".animations";
        JsonData::CheckKeys(animationsJson, LucianActionTable::kAnimationNames, true, animationsJsonContext);
        LucianAnimationDefinitionSet result;
        for (const LucianActionTable::AnimationEntry& row : kAnimations)
        {
            const char* name = row.Name;
            const LucianActionTable::AnimationMember member = row.Definition;
            LucianAnimationDefinition& animationDefinition = result.*member;
            animationDefinition = defaults;
            const std::string entryContext = animationsJsonContext + "." + name;
            ReadAnimationDefinition(JsonData::Object(animationsJson, name, animationsJsonContext), animationDefinition, false, entryContext);
            if (!animationDefinition.IsValid())
            {
                JsonData::Fail(entryContext, "contains values outside the allowed ranges.");
            }
        }
        return result;
    }
}

bool LucianDataLoader::LoadAnimationDefinitions(LucianAnimationDefinitionSet& outAnimationDefinitions, std::string& error)
{
    error.clear();
    try
    {
        outAnimationDefinitions = DecodeAnimationDefinitions(JsonData::LoadAsset(kAnimationDefinitionPath));
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

// ===== 書き込み（Debug のみ） =====
#if defined(_DEBUG)
namespace
{
    using OrderedJson = nlohmann::ordered_json;
    OrderedJson WriteAnimationDefinition(const LucianAnimationDefinition& value)
    {
        OrderedJson result = OrderedJson::object();
        result["animationFile"] = value.AnimationFile;
        result["mirrorAnimationFile"] = value.MirrorAnimationFile;
        result["loop"] = value.IsLooping;
        result["footIKEnabled"] = value.IsFootIKEnabled;
        result["footIKMinContactRange"] = JsonData::Number(value.FootIKMinContactRange);
        result["modelYawOffsetDegrees"] = JsonData::Number(value.ModelYawOffsetDegrees);
        return result;
    }


}

bool LucianDataLoader::SaveDroneBulletCameraInteraction(const CameraInteractionSettings& settings, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        OrderedJson interaction = OrderedJson::object();
        CameraInteractionSettingsLoader::Write(interaction, settings);
        interaction.erase("collisionEnabled");
        interaction.erase("occlusionFadeEnabled");
        document["drone"]["shooting"]["cameraInteraction"] = std::move(interaction);
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveAfterimagePlayback(const LucianAfterimageSettings& settings, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        OrderedJson& afterimage = document["afterimage"];
        afterimage.erase("seconds");
        afterimage["distance"] = JsonData::Number(settings.Distance);
        afterimage["flightSeconds"] = JsonData::Number(settings.FlightSeconds);
        afterimage["holdSeconds"] = JsonData::Number(settings.HoldSeconds);
        afterimage["fadeSeconds"] = JsonData::Number(settings.FadeSeconds);
        afterimage["curve"] = {
            {"launchTime", JsonData::Number(settings.LaunchControl.x)},
            {"launchDistance", JsonData::Number(settings.LaunchControl.y)},
            {"brakeTime", JsonData::Number(settings.BrakeControl.x)},
            {"brakeDistance", JsonData::Number(settings.BrakeControl.y)}
        };
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveSecondaryMotionSettings(const LucianSkirtSettings& skirt, const BoneSpringSettings& earSpring,
    const LucianRunLeanSettings& runLean, const LucianDroneHoldSwaySettings& droneHoldSway, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        const auto writeSpring = [](OrderedJson& object, const BoneSpringSettings& spring)
        {
            object["stiffness"] = JsonData::Number(spring.Stiffness);
            object["dampingRatePerSecond"] = JsonData::Number(spring.DampingRatePerSecond);
            object["inertia"] = JsonData::Number(spring.Inertia);
            object["maxDegrees"] = JsonData::Number(spring.MaxDegrees);
        };
        OrderedJson& object = document["skirt"];
        object["thighRadius"] = JsonData::Number(skirt.ThighRadius);
        object["springThighRadius"] = JsonData::Number(skirt.SpringThighRadius);
        object["calfRadius"] = JsonData::Number(skirt.CalfRadius);
        object["legMargin"] = JsonData::Number(skirt.LegMargin);
        object["springCalfRadius"] = JsonData::Number(skirt.SpringCalfRadius);
        object["springLegMargin"] = JsonData::Number(skirt.SpringLegMargin);
        object["followStrength"] = JsonData::Number(skirt.Cloth.FollowStrength);
        object["damping"] = JsonData::Number(skirt.Cloth.Damping);
        object["gravity"] = JsonData::Number(skirt.Cloth.Gravity);
        object["edgeStiffness"] = JsonData::Number(skirt.Cloth.EdgeStiffness);
        object["maxDisplacement"] = JsonData::Number(skirt.Cloth.MaxDisplacement);
        object["maxSpeed"] = JsonData::Number(skirt.Cloth.MaxSpeed);
        object["resetDistance"] = JsonData::Number(skirt.Cloth.ResetDistance);
        writeSpring(object["spring"], skirt.Spring);
        writeSpring(document["earSpring"], earSpring);
        if (document.contains("runLean") || runLean != LucianRunLeanSettings{})
        {
            OrderedJson& lean = document["runLean"];
            lean["minSpeed"] = JsonData::Number(runLean.MinSpeed);
            lean["turnDeadZoneDegreesPerSecond"] = JsonData::Number(runLean.TurnDeadZoneDegreesPerSecond);
            lean["degreesPerLateralAcceleration"] = JsonData::Number(runLean.DegreesPerLateralAcceleration);
            lean["maxDegrees"] = JsonData::Number(runLean.MaxDegrees);
            lean["leanRatePerSecond"] = JsonData::Number(runLean.LeanRatePerSecond);
            lean["returnRatePerSecond"] = JsonData::Number(runLean.ReturnRatePerSecond);
            lean["hipsShare"] = JsonData::Number(runLean.HipsShare);
        }
        OrderedJson& sway = document["droneHoldSway"];
        sway["maxDegrees"] = JsonData::Number(droneHoldSway.MaxDegrees);
        sway["degreesPerSpeed"] = JsonData::Number(droneHoldSway.DegreesPerSpeed);
        sway["ratePerSecond"] = JsonData::Number(droneHoldSway.RatePerSecond);
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveCombatSettings(const LucianCharacterData& data, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        document["hitInvincibleSeconds"] = JsonData::Number(data.HitInvincibleSeconds);
        OrderedJson& foot = document["footIK"];
        foot["searchUp"] = JsonData::Number(data.FootIK.SearchUp);
        foot["contactRange"] = JsonData::Number(data.FootIK.ContactRange);
        foot["soleOffset"] = JsonData::Number(data.FootIK.SoleOffset);
        foot["positionWeight"] = JsonData::Number(data.FootIK.PositionWeight);
        foot["rotationWeight"] = JsonData::Number(data.FootIK.RotationWeight);
        foot["maxPelvisDrop"] = JsonData::Number(data.FootIK.MaxPelvisDrop);
        foot["pelvisDropRatePerSecond"] = JsonData::Number(data.FootIK.PelvisDropRatePerSecond);
        OrderedJson& just = document["justEvade"];
        just["radiusScale"] = JsonData::Number(data.JustEvade.RadiusScale);
        just["messageSeconds"] = JsonData::Number(data.JustEvade.MessageSeconds);
        just["slowTimeScale"] = JsonData::Number(data.JustEvade.SlowTimeScale);
        just["slowSeconds"] = JsonData::Number(data.JustEvade.SlowSeconds);
        just["ignoreEvadedAttack"] = data.JustEvade.IsEvadedAttackIgnored;
        just["postInvincibilitySeconds"] = JsonData::Number(data.JustEvade.PostInvincibilitySeconds);
        OrderedJson& lock = document["lockOn"];
        lock["acquireDistance"] = JsonData::Number(data.LockOn.AcquireDistance);
        lock["releaseDistance"] = JsonData::Number(data.LockOn.ReleaseDistance);
        lock["switchStickDeadZone"] = JsonData::Number(data.LockOn.SwitchStickDeadZone);
        lock["attackAssistDistance"] = JsonData::Number(data.LockOn.AttackAssistDistance);
        OrderedJson& framing = lock["framing"];
        framing["nearLookDistance"] = JsonData::Number(data.LockFraming.NearLookDistance);
        framing["farLookDistance"] = JsonData::Number(data.LockFraming.FarLookDistance);
        framing["armYawSpeed"] = JsonData::Number(data.LockFraming.ArmYawSpeed);
        framing["armYawBoostStartDegrees"] = JsonData::Number(data.LockFraming.ArmYawBoostStartDegrees);
        framing["armYawBoostRatePerSecond"] = JsonData::Number(data.LockFraming.ArmYawBoostRatePerSecond);
        framing["armPitchDegrees"] = JsonData::Number(data.LockFraming.ArmPitchDegrees);
        framing["armPitchSpeed"] = JsonData::Number(data.LockFraming.ArmPitchSpeed);
        framing["armPitchHeightScale"] = JsonData::Number(data.LockFraming.ArmPitchHeightScale);
        framing["minArmLength"] = JsonData::Number(data.LockFraming.MinArmLength);
        framing["maxArmLength"] = JsonData::Number(data.LockFraming.MaxArmLength);
        framing["armDistanceScale"] = JsonData::Number(data.LockFraming.ArmDistanceScale);
        framing["armLengthSpeed"] = JsonData::Number(data.LockFraming.ArmLengthSpeed);
        framing["lockLookSpeed"] = JsonData::Number(data.LockFraming.LockLookSpeed);
        framing["lockLookRecenterRatePerSecond"] = JsonData::Number(data.LockFraming.LockLookRecenterRatePerSecond);
        framing["unlockLookSpeed"] = JsonData::Number(data.LockFraming.UnlockLookSpeed);
        document["drone"]["aimCameraFollowEnabled"] = data.Drone.IsAimCameraFollowEnabled;
        OrderedJson& footEffects = document["footContactEffects"];
        footEffects["landing"] = data.FootContactEffects.Landing;
        footEffects["dash"] = data.FootContactEffects.Dash;
        footEffects["dashSpacing"] = JsonData::Number(data.FootContactEffects.DashSpacing);
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveActionSettings(const LucianActionSettingsSet& actionSettingsSet, std::string& error)
{
    error.clear();
    try
    {
        if (!actionSettingsSet.IsValid())
        {
            JsonData::Fail("actions", "invalid action settings.");
        }
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        document.erase("cameraShots");
        LucianActionSettingsLoader::Write(document, actionSettingsSet);
        if (document.contains("footContactEffects"))
        {
            document["footContactEffects"].erase("jog");
            document["footContactEffects"].erase("run");
        }
        document["formatVersion"] = actionSettingsSet.AirJustEvadeAttack.Phases.empty() ? kGroundCounterFormatVersion : kCharacterFormatVersion;
        document.erase("justEvadeAttack");
        const LucianCharacterData decoded = DecodeCharacter(document);
        const LucianAnimationDefinitionSet animationDefinitions = DecodeAnimationDefinitions(JsonData::LoadAsset(kAnimationDefinitionPath));
        if (!decoded.ActionSettings.IsCompatible(animationDefinitions))
        {
            JsonData::Fail("actions", "incompatible with saved animations; save compatible animation settings first.");
        }
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveAnimationDefinitions(const LucianAnimationDefinitionSet& animationDefinitions, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kAnimationDefinitionPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeAnimationDefinitions(document);
        for (const LucianActionTable::AnimationEntry& row : kAnimations)
        {
            const char* name = row.Name;
            const LucianActionTable::AnimationMember member = row.Definition;
            if (!(animationDefinitions.*member).IsValid())
            {
                JsonData::Fail(std::string("animations.") + name, "invalid animation settings.");
            }
            OrderedJson entry = WriteAnimationDefinition(animationDefinitions.*member);
            JsonData::RemoveDefaults(entry, document["defaults"]);
            document["animations"][name] = std::move(entry);
        }
        const LucianAnimationDefinitionSet decoded = DecodeAnimationDefinitions(document);
        const LucianCharacterData character = DecodeCharacter(JsonData::LoadAsset(kCharacterPath));
        if (!character.ActionSettings.IsCompatible(decoded))
        {
            JsonData::Fail("animations", "incompatible with saved actions; save compatible action settings first.");
        }
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
#endif

// ===== 検証 =====
bool LucianDataLoader::ValidateEventResources(const LucianActionSettingsSet& actionSettingsSet, std::string& error)
{
    error.clear();
    std::vector<SoundDefinition> sounds;
    if (!SoundDefinitionsLoader::Load(sounds, error)) return false;

    CameraShotPresets shots;
    if (!CameraShotSettingsLoader::Load(shots, error)) return false;

    LucianSwordTrailStyleSet trailStyles;
    if (!LucianSwordTrailLoader::Load(trailStyles, error)) return false;

    for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
    {
        const char* name = row.Name;
        const LucianActionTable::SettingsMember member = row.Settings;
        const LucianActionSettings& actionSettings = actionSettingsSet.*member;
        if (!actionSettings.SwordTrail.empty())
        {
            const std::string context = std::string(name) + ".swordTrail: ";
            const bool isSwordSwung = std::any_of(std::begin(LucianActionTable::kActionStates), std::end(LucianActionTable::kActionStates),
                [member](const LucianActionTable::ActionStateEntry& entry)
                {
                    return entry.Settings == member && LucianActionTable::IsSwordSwung(entry.AttackShape);
                });
            if (!isSwordSwung)
            {
                error = context + "only actions that swing the sword draw a trail.";
                return false;
            }
            if (!trailStyles.Find(actionSettings.SwordTrail))
            {
                error = context + "unknown " + actionSettings.SwordTrail + " (not in the styles of " + LucianSwordTrailLoader::kPath + ")";
                return false;
            }
        }
        for (std::size_t index = 0; index < actionSettings.Events.size(); ++index)
        {
            const LucianActionEventDefinition& event = actionSettings.Events[index];
            const std::string context = std::string(name) + ".events[" + std::to_string(index) + "].name: ";
            const LucianActionEventKind kind = GetLucianActionEventKind(event.Name);
            if (kind == LucianActionEventKind::Sound || kind == LucianActionEventKind::Footstep)
            {
                const std::string soundName(GetLucianActionEventResourceName(event.Name));
                const std::vector<SoundDefinition>::iterator found = std::find_if(sounds.begin(), sounds.end(), [&soundName](const SoundDefinition& sound) { return sound.Name == soundName; });
                if (found == sounds.end())
                {
                    error = context + "unknown " + event.Name;
                    return false;
                }
                if (found->Settings.IsLooping && event.Playback == SoundPlayback::OneShot)
                {
                    error = context + "playback OneShot cannot be used with a looping sound.";
                    return false;
                }
                if (kind == LucianActionEventKind::Footstep && found->Settings.IsLooping)
                {
                    error = context + "footstep sounds must be one-shot.";
                    return false;
                }
                if (found->Settings.Category == SoundCategory::BGM || (found->Settings.IsLooping && event.Repeat == LucianEventRepeat::EachLoop))
                {
                    error = context + "action sounds must be SE; a looping sound uses repeat once.";
                    return false;
                }
            }
            if (kind == LucianActionEventKind::Footstep && !event.FootstepDust.empty())
            {
                ParticleEffectData effect;
                const std::string dustContext = std::string(name) + ".events[" + std::to_string(index) + "].dustEffect: ";
                if (!ParticleEffectLoader::Load(event.FootstepDust, effect, error))
                {
                    error = dustContext + error;
                    return false;
                }
                if (effect.IsLooping)
                {
                    error = dustContext + "footstep dust must be one-shot.";
                    return false;
                }
            }
            else if (kind == LucianActionEventKind::Camera)
            {
                if (!shots.contains(GetLucianActionEventResourceName(event.Name)))
                {
                    error = context + "unknown " + event.Name + " (not in camera_shots.json)";
                    return false;
                }
            }
            else if (kind == LucianActionEventKind::Expression)
            {
                if (!actionSettingsSet.Expressions.contains(GetLucianActionEventResourceName(event.Name)))
                {
                    error = context + "unknown " + event.Name + " (not in expressions)";
                    return false;
                }
            }
            else if (kind == LucianActionEventKind::Effect)
            {
                ParticleEffectData effect;
                if (!ParticleEffectLoader::Load(std::string(GetLucianActionEventResourceName(event.Name)), effect, error))
                {
                    error = context + error;
                    return false;
                }
                if (effect.IsLooping && event.Repeat == LucianEventRepeat::EachLoop)
                {
                    error = context + "a looping effect uses repeat once.";
                    return false;
                }
            }
        }
        // 詰め寄りの間だけ出し続けるため、循環するエフェクトに限る。
        for (std::size_t index = 0; index < actionSettings.ChargeLevels.size(); ++index)
        {
            const std::string& rushEffect = actionSettings.ChargeLevels[index].RushEffect;
            if (rushEffect.empty()) continue;

            const std::string context = std::string(name) + ".chargeLevels[" + std::to_string(index) + "].rushEffect: ";
            ParticleEffectData effect;
            if (!ParticleEffectLoader::Load(rushEffect, effect, error))
            {
                error = context + error;
                return false;
            }
            if (!effect.IsLooping)
            {
                error = context + "must be a looping effect (loop: true).";
                return false;
            }
        }
    }
    return true;
}
