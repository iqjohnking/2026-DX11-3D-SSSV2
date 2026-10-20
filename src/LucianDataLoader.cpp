#include "LucianDataLoader.h"

#include <array>
#include <stdexcept>
#include <utility>
#include "JsonData.h"

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    using ActionMember = LucianActionSettings LucianActionSettingsSet::*;
    constexpr std::array<std::pair<const char*, ActionMember>, 18> kActions =
    {{
        {"Idle", &LucianActionSettingsSet::Idle},
        {"CombatIdle", &LucianActionSettingsSet::CombatIdle},
        {"Walk", &LucianActionSettingsSet::Walk},
        {"Jog", &LucianActionSettingsSet::Jog},
        {"Run", &LucianActionSettingsSet::Run},
        {"RunTurn180", &LucianActionSettingsSet::RunTurn180},
        {"DashForward", &LucianActionSettingsSet::DashForward},
        {"DashBackward", &LucianActionSettingsSet::DashBackward},
        {"AttackA", &LucianActionSettingsSet::AttackA},
        {"AttackARecovery", &LucianActionSettingsSet::AttackARecovery},
        {"AttackB", &LucianActionSettingsSet::AttackB},
        {"AttackBRecovery", &LucianActionSettingsSet::AttackBRecovery},
        {"AttackC", &LucianActionSettingsSet::AttackC},
        {"JumpStart", &LucianActionSettingsSet::JumpStart},
        {"AirIdle", &LucianActionSettingsSet::AirIdle},
        {"Land", &LucianActionSettingsSet::Land},
        {"DoubleJump", &LucianActionSettingsSet::DoubleJump},
        {"HeavyAttack", &LucianActionSettingsSet::HeavyAttack},
    }};
    // 空中重攻撃の攻撃設定は他の動作と同じ形式で actions に置く。
    constexpr const char* kAirHeavyAttack = "AirHeavyAttack";

    using AnimationMember = LucianAnimationDefinition LucianAnimationDefinitionSet::*;
    constexpr std::array<std::pair<const char*, AnimationMember>, 18> kAnimations =
    {{
        {"Idle", &LucianAnimationDefinitionSet::Idle},
        {"CombatIdle", &LucianAnimationDefinitionSet::CombatIdle},
        {"Walk", &LucianAnimationDefinitionSet::Walk},
        {"Jog", &LucianAnimationDefinitionSet::Jog},
        {"Run", &LucianAnimationDefinitionSet::Run},
        {"RunTurn180", &LucianAnimationDefinitionSet::RunTurn180},
        {"DashForward", &LucianAnimationDefinitionSet::DashForward},
        {"DashBackward", &LucianAnimationDefinitionSet::DashBackward},
        {"AttackA", &LucianAnimationDefinitionSet::AttackA},
        {"AttackARecovery", &LucianAnimationDefinitionSet::AttackARecovery},
        {"AttackB", &LucianAnimationDefinitionSet::AttackB},
        {"AttackBRecovery", &LucianAnimationDefinitionSet::AttackBRecovery},
        {"AttackC", &LucianAnimationDefinitionSet::AttackC},
        {"JumpStart", &LucianAnimationDefinitionSet::JumpStart},
        {"AirIdle", &LucianAnimationDefinitionSet::AirIdle},
        {"Land", &LucianAnimationDefinitionSet::Land},
        {"HeavyAttack", &LucianAnimationDefinitionSet::HeavyAttack},
        {"AirHeavyAttack", &LucianAnimationDefinitionSet::AirHeavyAttack},
    }};

    void ReadAttack(const Json& object, AttackSettings& attack, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"damage", "type", "strength", "knockbackSpeed", "launchSpeed",
            "knockbackSeconds", "shakeDistance", "shakeSeconds"}, requireAll, context);
        JsonData::Read(object, "damage", attack.Damage, context);
        JsonData::ReadEnum(object, "type", attack.Type, {{"Melee", AttackType::Melee}, {"Ranged", AttackType::Ranged}},
            context);
        JsonData::ReadEnum(object, "strength", attack.Strength, {{"None", HitStrength::None},
            {"Light", HitStrength::Light}, {"Medium", HitStrength::Medium}, {"Heavy", HitStrength::Heavy}}, context);
        JsonData::Read(object, "knockbackSpeed", attack.KnockbackSpeed, context);
        JsonData::Read(object, "launchSpeed", attack.LaunchSpeed, context);
        JsonData::Read(object, "knockbackSeconds", attack.KnockbackSeconds, context);
        JsonData::Read(object, "shakeDistance", attack.ShakeDistance, context);
        JsonData::Read(object, "shakeSeconds", attack.ShakeSeconds, context);
    }

    // requireAll は defaults 用。各動作は差分だけを書く。
    void ReadAction(const Json& object, LucianActionSettings& action, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"attackHitboxCenter", "attackHitboxRadius", "attack", "startSpeed", "maxSpeed",
            "acceleration", "deceleration", "turnDegreesPerSecond", "minimumTurnSpeedScale", "durationSeconds",
            "accelerationSeconds", "decelerationSeconds", "allowLedgeFall", "forwardDistance",
            "moveStartNormalizedTime", "moveEndNormalizedTime", "timeoutSeconds", "directionMemorySeconds",
            "directionDot", "turnSeconds", "comboInputLeadSeconds", "comboGate", "moveCancelTailSeconds",
            "jumpVelocity", "inputBufferSeconds"}, requireAll, context);
        JsonData::Read(object, "attackHitboxCenter", action.AttackHitboxCenter, context);
        JsonData::Read(object, "attackHitboxRadius", action.AttackHitboxRadius, context);
        if (object.contains("attack"))
            ReadAttack(JsonData::Object(object, "attack", context), action.Attack, requireAll, context + ".attack");
        JsonData::Read(object, "startSpeed", action.StartSpeed, context);
        JsonData::Read(object, "maxSpeed", action.MaxSpeed, context);
        JsonData::Read(object, "acceleration", action.Acceleration, context);
        JsonData::Read(object, "deceleration", action.Deceleration, context);
        JsonData::Read(object, "turnDegreesPerSecond", action.TurnDegreesPerSecond, context);
        JsonData::Read(object, "minimumTurnSpeedScale", action.MinimumTurnSpeedScale, context);
        JsonData::Read(object, "durationSeconds", action.DurationSeconds, context);
        JsonData::Read(object, "accelerationSeconds", action.AccelerationSeconds, context);
        JsonData::Read(object, "decelerationSeconds", action.DecelerationSeconds, context);
        JsonData::Read(object, "allowLedgeFall", action.AllowLedgeFall, context);
        JsonData::Read(object, "forwardDistance", action.ForwardDistance, context);
        JsonData::Read(object, "moveStartNormalizedTime", action.MoveStartNormalizedTime, context);
        JsonData::Read(object, "moveEndNormalizedTime", action.MoveEndNormalizedTime, context);
        JsonData::Read(object, "timeoutSeconds", action.TimeoutSeconds, context);
        JsonData::Read(object, "directionMemorySeconds", action.DirectionMemorySeconds, context);
        JsonData::Read(object, "directionDot", action.DirectionDot, context);
        JsonData::Read(object, "turnSeconds", action.TurnSeconds, context);
        JsonData::Read(object, "comboInputLeadSeconds", action.ComboInputLeadSeconds, context);
        JsonData::Read(object, "comboGate", action.ComboGate, context);
        JsonData::Read(object, "moveCancelTailSeconds", action.MoveCancelTailSeconds, context);
        JsonData::Read(object, "jumpVelocity", action.JumpVelocity, context);
        JsonData::Read(object, "inputBufferSeconds", action.InputBufferSeconds, context);
    }

    LucianActionSettingsSet ReadActions(const Json& document, const std::string& context)
    {
        LucianActionSettings defaults;
        ReadAction(JsonData::Object(document, "actionDefaults", context), defaults, true, context + ".actionDefaults");
        const Json& actions = JsonData::Object(document, "actions", context);
        const std::string actionsContext = context + ".actions";
        JsonData::CheckKeys(actions, {"Idle", "CombatIdle", "Walk", "Jog", "Run", "RunTurn180", "DashForward",
            "DashBackward", "AttackA", "AttackARecovery", "AttackB", "AttackBRecovery", "AttackC", "JumpStart",
            "AirIdle", "Land", "DoubleJump", "HeavyAttack", kAirHeavyAttack}, true, actionsContext);
        LucianActionSettingsSet result;
        for (const auto& [name, member] : kActions)
        {
            LucianActionSettings& action = result.*member;
            action = defaults;
            ReadAction(JsonData::Object(actions, name, actionsContext), action, false, actionsContext + "." + name);
        }
        LucianAirHeavyAttackSettings& airHeavy = result.AirHeavyAttack;
        airHeavy.Combat = defaults;
        ReadAction(JsonData::Object(actions, kAirHeavyAttack, actionsContext), airHeavy.Combat, false,
            actionsContext + "." + kAirHeavyAttack);
        const std::string airContext = context + ".airHeavyAttack";
        const Json& air = JsonData::Object(document, "airHeavyAttack", context);
        JsonData::CheckKeys(air, {"riseHeight", "riseSeconds", "hoverSeconds", "fallSpeed", "landingHoldSeconds"},
            true, airContext);
        JsonData::Read(air, "riseHeight", airHeavy.RiseHeight, airContext);
        JsonData::Read(air, "riseSeconds", airHeavy.RiseSeconds, airContext);
        JsonData::Read(air, "hoverSeconds", airHeavy.HoverSeconds, airContext);
        JsonData::Read(air, "fallSpeed", airHeavy.FallSpeed, airContext);
        JsonData::Read(air, "landingHoldSeconds", airHeavy.LandingHoldSeconds, airContext);
        if (!result.IsValid()) JsonData::Fail(actionsContext, "contains values outside the allowed ranges.");
        return result;
    }

    void ReadAnimation(const Json& object, LucianAnimationDefinition& animation, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"animationFile", "loop", "playbackSpeed", "startNormalizedTime",
            "holdNormalizedTime", "blendSeconds", "footIKEnabled", "footIKSearchDown", "footIKContactRange",
            "modelYawOffsetDegrees", "events"}, requireAll, context);
        JsonData::Read(object, "animationFile", animation.AnimationFile, context);
        JsonData::Read(object, "loop", animation.Loop, context);
        JsonData::Read(object, "playbackSpeed", animation.PlaybackSpeed, context);
        JsonData::Read(object, "startNormalizedTime", animation.StartNormalizedTime, context);
        JsonData::Read(object, "holdNormalizedTime", animation.HoldNormalizedTime, context);
        JsonData::Read(object, "blendSeconds", animation.BlendSeconds, context);
        JsonData::Read(object, "footIKEnabled", animation.FootIKEnabled, context);
        JsonData::Read(object, "footIKSearchDown", animation.FootIKSearchDown, context);
        JsonData::Read(object, "footIKContactRange", animation.FootIKContactRange, context);
        JsonData::Read(object, "modelYawOffsetDegrees", animation.ModelYawOffsetDegrees, context);
        if (object.contains("events")) JsonData::ReadEvents(object, "events", animation.Events, context);
    }
}

bool LucianDataLoader::LoadCharacter(LucianCharacterData& outData, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kCharacterPath;
        const Json document = JsonData::LoadAsset(kCharacterPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "movement", "footIK", "skirt", "sword", "drone",
            "actionDefaults", "actions", "airHeavyAttack"}, true, context);
        LucianCharacterData data;
        JsonData::Read(document, "maxHealth", data.MaxHealth, context);
        if (data.MaxHealth <= 0) JsonData::Fail(context + ".maxHealth", "must be positive.");

        const Json& movement = JsonData::Object(document, "movement", context);
        JsonData::CheckKeys(movement, {"gravity"}, true, context + ".movement");
        JsonData::Read(movement, "gravity", data.Movement.Gravity, context + ".movement");

        const std::string footContext = context + ".footIK";
        const Json& foot = JsonData::Object(document, "footIK", context);
        JsonData::CheckKeys(foot, {"searchUp", "searchDown", "contactRange", "soleOffset", "positionWeight",
            "rotationWeight"}, true, footContext);
        JsonData::Read(foot, "searchUp", data.FootIK.SearchUp, footContext);
        JsonData::Read(foot, "searchDown", data.FootIK.SearchDown, footContext);
        JsonData::Read(foot, "contactRange", data.FootIK.ContactRange, footContext);
        JsonData::Read(foot, "soleOffset", data.FootIK.SoleOffset, footContext);
        JsonData::Read(foot, "positionWeight", data.FootIK.PositionWeight, footContext);
        JsonData::Read(foot, "rotationWeight", data.FootIK.RotationWeight, footContext);
        // 範囲は FootIK::Settings の判定を共用する。
        const auto requireFoot = [&footContext](bool valid, const char* key, const char* message)
        {
            if (!valid) JsonData::Fail(footContext + "." + key, message);
        };
        const FootIK::Settings& footIK = data.FootIK;
        requireFoot(FootIK::Settings::IsValidDistance(footIK.SearchUp), "searchUp", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.SearchDown), "searchDown", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.ContactRange), "contactRange", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidOffset(footIK.SoleOffset), "soleOffset", "must be finite.");
        requireFoot(FootIK::Settings::IsValidWeight(footIK.PositionWeight), "positionWeight",
            "must be between 0 and 1.");
        requireFoot(FootIK::Settings::IsValidWeight(footIK.RotationWeight), "rotationWeight",
            "must be between 0 and 1.");
        if (!footIK.IsValid()) JsonData::Fail(footContext, "contains values outside the allowed ranges.");

        const std::string skirtContext = context + ".skirt";
        const Json& skirt = JsonData::Object(document, "skirt", context);
        JsonData::CheckKeys(skirt, {"thighRadius", "calfRadius", "legMargin", "followStrength", "damping", "gravity",
            "edgeStiffness", "maxDisplacement", "maxSpeed", "resetDistance"}, true, skirtContext);
        JsonData::Read(skirt, "thighRadius", data.Skirt.ThighRadius, skirtContext);
        JsonData::Read(skirt, "calfRadius", data.Skirt.CalfRadius, skirtContext);
        JsonData::Read(skirt, "legMargin", data.Skirt.LegMargin, skirtContext);
        if (data.Skirt.ThighRadius <= 0.0f || data.Skirt.CalfRadius <= 0.0f || data.Skirt.LegMargin < 0.0f)
            JsonData::Fail(skirtContext, "radii must be positive and the margin must not be negative.");
        SkirtClothSettings& cloth = data.Skirt.Cloth;
        JsonData::Read(skirt, "followStrength", cloth.FollowStrength, skirtContext);
        JsonData::Read(skirt, "damping", cloth.Damping, skirtContext);
        JsonData::Read(skirt, "gravity", cloth.Gravity, skirtContext);
        JsonData::Read(skirt, "edgeStiffness", cloth.EdgeStiffness, skirtContext);
        JsonData::Read(skirt, "maxDisplacement", cloth.MaxDisplacement, skirtContext);
        JsonData::Read(skirt, "maxSpeed", cloth.MaxSpeed, skirtContext);
        JsonData::Read(skirt, "resetDistance", cloth.ResetDistance, skirtContext);

        const std::string swordContext = context + ".sword";
        const Json& sword = JsonData::Object(document, "sword", context);
        JsonData::CheckKeys(sword, {"gripPosition", "gripRotationDegrees", "backPosition", "backRotationDegrees",
            "backFollowSpeed"}, true, swordContext);
        JsonData::Read(sword, "gripPosition", data.Sword.GripPosition, swordContext);
        JsonData::Read(sword, "gripRotationDegrees", data.Sword.GripRotationDegrees, swordContext);
        JsonData::Read(sword, "backPosition", data.Sword.BackPosition, swordContext);
        JsonData::Read(sword, "backRotationDegrees", data.Sword.BackRotationDegrees, swordContext);
        JsonData::Read(sword, "backFollowSpeed", data.Sword.BackFollowSpeed, swordContext);

        const std::string droneContext = context + ".drone";
        const Json& drone = JsonData::Object(document, "drone", context);
        JsonData::CheckKeys(drone, {"offset", "followSpeed", "rotationSpeed", "displayDiameter"}, true, droneContext);
        JsonData::Read(drone, "offset", data.Drone.Offset, droneContext);
        JsonData::Read(drone, "followSpeed", data.Drone.FollowSpeed, droneContext);
        JsonData::Read(drone, "rotationSpeed", data.Drone.RotationSpeed, droneContext);
        JsonData::Read(drone, "displayDiameter", data.Drone.DisplayDiameter, droneContext);

        data.Actions = ReadActions(document, context);
        outData = std::move(data);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool LucianDataLoader::LoadAnimations(LucianAnimationDefinitionSet& outAnimations, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kAnimationPath;
        const Json document = JsonData::LoadAsset(kAnimationPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "animations"}, true, context);
        LucianAnimationDefinition defaults;
        ReadAnimation(JsonData::Object(document, "defaults", context), defaults, true, context + ".defaults");
        const Json& animations = JsonData::Object(document, "animations", context);
        const std::string animationsContext = context + ".animations";
        JsonData::CheckKeys(animations, {"Idle", "CombatIdle", "Walk", "Jog", "Run", "RunTurn180", "DashForward",
            "DashBackward", "AttackA", "AttackARecovery", "AttackB", "AttackBRecovery", "AttackC", "JumpStart",
            "AirIdle", "Land", "HeavyAttack", "AirHeavyAttack"}, true, animationsContext);
        LucianAnimationDefinitionSet result;
        for (const auto& [name, member] : kAnimations)
        {
            LucianAnimationDefinition& animation = result.*member;
            animation = defaults;
            const std::string entryContext = animationsContext + "." + name;
            ReadAnimation(JsonData::Object(animations, name, animationsContext), animation, false, entryContext);
            if (!animation.IsValid()) JsonData::Fail(entryContext, "contains values outside the allowed ranges.");
        }
        outAnimations = std::move(result);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
