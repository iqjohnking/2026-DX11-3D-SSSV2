#include "LucianDataLoader.h"

#include <array>
#include <stdexcept>
#include <utility>
#include "JsonData.h"

namespace
{
    using Json = nlohmann::json;
    // lucian_animations.json の形式。2 で混合時間を転場設定へ移した。
    constexpr int kFormatVersion = 2;

    using ActionMember = LucianActionSettings LucianActionSettingsSet::*;
    constexpr std::array<std::pair<const char*, ActionMember>, 17> kActions =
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
        {"AttackB", &LucianActionSettingsSet::AttackB},
        {"AttackC", &LucianActionSettingsSet::AttackC},
        {"JumpStart", &LucianActionSettingsSet::JumpStart},
        {"AirIdle", &LucianActionSettingsSet::AirIdle},
        {"Land", &LucianActionSettingsSet::Land},
        {"DoubleJump", &LucianActionSettingsSet::DoubleJump},
        {"HeavyAttack", &LucianActionSettingsSet::HeavyAttack},
        {"AirHeavyAttack", &LucianActionSettingsSet::AirHeavyAttack},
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

    // 動作が要求する再生方法。requireAll は phaseDefaults 用。
    void ReadPlayback(const Json& object, LucianPlaybackSettings& playback, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"playbackSpeed", "startNormalizedTime", "holdNormalizedTime"},
            requireAll, context);
        JsonData::Read(object, "playbackSpeed", playback.PlaybackSpeed, context);
        JsonData::Read(object, "startNormalizedTime", playback.StartNormalizedTime, context);
        JsonData::Read(object, "holdNormalizedTime", playback.HoldNormalizedTime, context);
        if (!playback.IsValid()) JsonData::Fail(context, "speed must be positive, start must be before hold within 0 to 1.");
    }

    void ReadPhaseValues(const Json& object, LucianActionPhaseSettings& phase, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"durationSeconds", "moveCancelTailSeconds", "allowLedgeFall", "forwardDistance",
            "moveStartNormalizedTime", "moveEndNormalizedTime", "riseHeight", "fallSpeed", "playback"}, requireAll, context);
        JsonData::Read(object, "durationSeconds", phase.DurationSeconds, context);
        JsonData::Read(object, "moveCancelTailSeconds", phase.MoveCancelTailSeconds, context);
        JsonData::Read(object, "allowLedgeFall", phase.AllowLedgeFall, context);
        JsonData::Read(object, "forwardDistance", phase.ForwardDistance, context);
        JsonData::Read(object, "moveStartNormalizedTime", phase.MoveStartNormalizedTime, context);
        JsonData::Read(object, "moveEndNormalizedTime", phase.MoveEndNormalizedTime, context);
        JsonData::Read(object, "riseHeight", phase.RiseHeight, context);
        JsonData::Read(object, "fallSpeed", phase.FallSpeed, context);
        if (object.contains("playback")) ReadPlayback(JsonData::Object(object, "playback", context), phase.Playback, requireAll, context + ".playback");
    }

    void ReadActionEvents(const Json& object, LucianActionSettings& action, const std::string& context)
    {
        if (!object.contains("events")) return;
        const Json& events = object["events"];
        const std::string eventsContext = context + ".events";
        if (!events.is_array()) JsonData::Fail(eventsContext, "expected an array.");
        action.Events.clear();
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const Json& entry = events[i];
            const std::string entryContext = eventsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"name", "progress", "phase"}, false, entryContext);
            for (const char* key : {"name", "progress"})
                if (!entry.contains(key)) JsonData::Fail(entryContext + "." + key, "is required.");
            LucianActionEventDefinition event;
            JsonData::Read(entry, "name", event.Name, entryContext);
            JsonData::Read(entry, "progress", event.Progress, entryContext);
            if (event.Name.empty()) JsonData::Fail(entryContext + ".name", "must not be empty.");
            if (event.Progress < 0.0f || event.Progress > 1.0f)
                JsonData::Fail(entryContext + ".progress", "must be within 0 to 1.");
            if (entry.contains("phase"))
            {
                LucianPhase phase = LucianPhase::Main;
                JsonData::ReadEnum(entry, "phase", phase, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing}}, entryContext);
                event.Phase = phase;
            }
            action.Events.push_back(event);
        }
    }

    void ReadCancelWindows(const Json& object, LucianActionSettings& action, const std::string& context)
    {
        if (!object.contains("cancelWindows")) return;
        const Json& windows = object["cancelWindows"];
        const std::string windowsContext = context + ".cancelWindows";
        if (!windows.is_array()) JsonData::Fail(windowsContext, "expected an array.");
        action.CancelWindows.clear();
        for (std::size_t i = 0; i < windows.size(); ++i)
        {
            const Json& entry = windows[i];
            const std::string entryContext = windowsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"targets", "phase", "startProgress", "endProgress"}, false, entryContext);
            for (const char* key : {"targets", "startProgress", "endProgress"})
                if (!entry.contains(key)) JsonData::Fail(entryContext + "." + key, "is required.");
            LucianActionCancelWindowSettings window;
            const Json& targets = entry["targets"];
            if (!targets.is_array() || targets.empty()) JsonData::Fail(entryContext + ".targets", "expected a non-empty array.");
            for (std::size_t j = 0; j < targets.size(); ++j)
            {
                const std::string targetContext = entryContext + ".targets[" + std::to_string(j) + "]";
                if (!targets[j].is_string()) JsonData::Fail(targetContext, "expected an action name.");
                const std::string name = targets[j].get<std::string>();
                if (name == "DashForward") window.Targets.push_back(LucianActionState::DashForward);
                else if (name == "DashBackward") window.Targets.push_back(LucianActionState::DashBackward);
                else if (name == "JumpStart") window.Targets.push_back(LucianActionState::JumpStart);
                else JsonData::Fail(targetContext, "expected DashForward, DashBackward or JumpStart.");
            }
            if (entry.contains("phase"))
            {
                LucianPhase phase = LucianPhase::Main;
                JsonData::ReadEnum(entry, "phase", phase, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing}}, entryContext);
                window.Phase = phase;
            }
            JsonData::Read(entry, "startProgress", window.StartProgress, entryContext);
            JsonData::Read(entry, "endProgress", window.EndProgress, entryContext);
            action.CancelWindows.push_back(std::move(window));
        }
    }

    // requireAll は defaults 用。各動作は差分だけを書く。
    void ReadAction(const Json& object, LucianActionSettings& action, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"attackHitboxCenter", "attackHitboxRadius", "attack", "startSpeed", "maxSpeed",
            "acceleration", "deceleration", "turnDegreesPerSecond", "minimumTurnSpeedScale",
            "accelerationSeconds", "decelerationSeconds",
            "timeoutSeconds", "directionMemorySeconds",
            "directionDot", "turnSeconds", "comboInputLeadSeconds", "comboGate",
            "jumpVelocity", "inputBufferSeconds", "events", "cancelWindows"}, requireAll, context);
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
        JsonData::Read(object, "accelerationSeconds", action.AccelerationSeconds, context);
        JsonData::Read(object, "decelerationSeconds", action.DecelerationSeconds, context);
        JsonData::Read(object, "timeoutSeconds", action.TimeoutSeconds, context);
        JsonData::Read(object, "directionMemorySeconds", action.DirectionMemorySeconds, context);
        JsonData::Read(object, "directionDot", action.DirectionDot, context);
        JsonData::Read(object, "turnSeconds", action.TurnSeconds, context);
        JsonData::Read(object, "comboInputLeadSeconds", action.ComboInputLeadSeconds, context);
        JsonData::Read(object, "comboGate", action.ComboGate, context);
        JsonData::Read(object, "jumpVelocity", action.JumpVelocity, context);
        JsonData::Read(object, "inputBufferSeconds", action.InputBufferSeconds, context);
        ReadActionEvents(object, action, context);
        ReadCancelWindows(object, action, context);
    }

    LucianActionSettingsSet ReadActions(const Json& document, const std::string& context)
    {
        LucianActionSettings defaults;
        ReadAction(JsonData::Object(document, "actionDefaults", context), defaults, true, context + ".actionDefaults");
        const Json& actions = JsonData::Object(document, "actions", context);
        const std::string actionsContext = context + ".actions";
        JsonData::CheckKeys(actions, {"Idle", "CombatIdle", "Walk", "Jog", "Run", "RunTurn180", "DashForward",
            "DashBackward", "AttackA", "AttackB", "AttackC", "JumpStart",
            "AirIdle", "Land", "DoubleJump", "HeavyAttack", kAirHeavyAttack}, true, actionsContext);
        LucianActionPhaseSettings phaseDefaults;
        ReadPhaseValues(JsonData::Object(document, "phaseDefaults", context), phaseDefaults, true, context + ".phaseDefaults");
        LucianActionSettingsSet result;
        for (const auto& [name, member] : kActions)
        {
            LucianActionSettings& action = result.*member;
            action = defaults;
            const std::string actionContext = actionsContext + "." + name;
            Json entry = JsonData::Object(actions, name, actionsContext);
            if (!entry.contains("phases") || !entry["phases"].is_array() || entry["phases"].empty())
                JsonData::Fail(actionContext + ".phases", "expected a non-empty array.");
            for (std::size_t index = 0; index < entry["phases"].size(); ++index)
            {
                Json phaseJson = entry["phases"][index];
                const std::string phaseContext = actionContext + ".phases[" + std::to_string(index) + "]";
                JsonData::RequireObject(phaseJson, phaseContext);
                for (const char* key : {"name", "animation", "end"})
                    if (!phaseJson.contains(key)) JsonData::Fail(phaseContext + "." + key, "is required.");
                LucianActionPhaseSettings phase = phaseDefaults;
                JsonData::ReadEnum(phaseJson, "name", phase.Name, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing}}, phaseContext);
                std::string animationName;
                JsonData::Read(phaseJson, "animation", animationName, phaseContext);
                phase.Animation = LucianAnimationState::Count;
                for (std::size_t i = 0; i < kAnimations.size(); ++i)
                    if (animationName == kAnimations[i].first) phase.Animation = static_cast<LucianAnimationState>(i);
                if (phase.Animation == LucianAnimationState::Count) JsonData::Fail(phaseContext + ".animation", "unknown animation.");
                JsonData::ReadEnum(phaseJson, "end", phase.End, {{"Animation", LucianPhaseEnd::Animation}, {"Time", LucianPhaseEnd::Time},
                    {"Input", LucianPhaseEnd::Input}, {"Grounded", LucianPhaseEnd::Grounded}, {"TimeAndHold", LucianPhaseEnd::TimeAndHold}}, phaseContext);
                phaseJson.erase("name"); phaseJson.erase("animation"); phaseJson.erase("end");
                ReadPhaseValues(phaseJson, phase, false, phaseContext);
                if (!phase.IsValid()) JsonData::Fail(phaseContext, "invalid duration, movement range or playback.");
                action.Phases.push_back(phase);
            }
            entry.erase("phases");
            ReadAction(entry, action, false, actionContext);
            for (std::size_t i = 0; i < action.Events.size(); ++i)
                if (!action.Events[i].IsValid(action.Phases))
                    JsonData::Fail(actionContext + ".events[" + std::to_string(i) + "]",
                        "invalid phase or progress; indefinite actions require a phase, and indefinite phases only support progress 0.");
            for (std::size_t i = 0; i < action.CancelWindows.size(); ++i)
                if (!action.CancelWindows[i].IsValid(action.Phases))
                    JsonData::Fail(actionContext + ".cancelWindows[" + std::to_string(i) + "]",
                        "invalid targets, phase or progress range; indefinite phases only allow the full phase (0 to 1).");
        }
        if (!result.IsValid()) JsonData::Fail(actionsContext, "contains values outside the allowed ranges.");
        return result;
    }

    void ReadAnimation(const Json& object, LucianAnimationDefinition& animation, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"animationFile", "loop", "footIKEnabled", "footIKSearchDown",
            "footIKContactRange", "modelYawOffsetDegrees"}, requireAll, context);
        JsonData::Read(object, "animationFile", animation.AnimationFile, context);
        JsonData::Read(object, "loop", animation.Loop, context);
        JsonData::Read(object, "footIKEnabled", animation.FootIKEnabled, context);
        JsonData::Read(object, "footIKSearchDown", animation.FootIKSearchDown, context);
        JsonData::Read(object, "footIKContactRange", animation.FootIKContactRange, context);
        JsonData::Read(object, "modelYawOffsetDegrees", animation.ModelYawOffsetDegrees, context);
    }
}

bool LucianDataLoader::LoadCharacter(LucianCharacterData& outData, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kCharacterPath;
        const Json document = JsonData::LoadAsset(kCharacterPath);
        JsonData::RequireFormatVersion(document, 3, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "movement", "footIK", "skirt", "sword", "drone",
            "actionDefaults", "phaseDefaults", "actions"}, true, context);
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
