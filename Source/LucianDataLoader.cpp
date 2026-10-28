#include "LucianDataLoader.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "JsonData.h"
#include "AttackSettingsLoader.h"
#include "SoundDefinitionsLoader.h"
#include "ParticleEffectPresets.h"
#if defined(_DEBUG)
#include "JsonFile.h"
#include "ResourceManager.h"
#endif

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

    // 動作が要求する再生方法。requireAll は phaseDefaults 用。
    void ReadPlayback(const Json& object, LucianPlaybackSettings& playback, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"playbackSpeed", "startClipRatio", "holdClipRatio"},
            isAllRequired, context);
        JsonData::Read(object, "playbackSpeed", playback.PlaybackSpeed, context);
        JsonData::Read(object, "startClipRatio", playback.StartNormalizedTime, context);
        JsonData::Read(object, "holdClipRatio", playback.HoldNormalizedTime, context);
        if (!playback.IsValid())
        {
            JsonData::Fail(context, "playbackSpeed must be positive, and startClipRatio must be less than holdClipRatio within 0 to 1.");
        }
    }

    void ReadPhaseValues(const Json& object, LucianActionPhaseSettings& phase, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"durationSeconds", "moveCancelTailSeconds", "allowLedgeFall", "forwardDistance",
            "moveStartClipRatio", "moveEndClipRatio", "riseHeight", "fallSpeed", "playback"}, isAllRequired, context);
        JsonData::Read(object, "durationSeconds", phase.DurationSeconds, context);
        JsonData::Read(object, "moveCancelTailSeconds", phase.MoveCancelTailSeconds, context);
        JsonData::Read(object, "allowLedgeFall", phase.IsLedgeFallAllowed, context);
        JsonData::Read(object, "forwardDistance", phase.ForwardDistance, context);
        JsonData::Read(object, "moveStartClipRatio", phase.MoveStartNormalizedTime, context);
        JsonData::Read(object, "moveEndClipRatio", phase.MoveEndNormalizedTime, context);
        JsonData::Read(object, "riseHeight", phase.RiseHeight, context);
        JsonData::Read(object, "fallSpeed", phase.FallSpeed, context);
        if (object.contains("playback"))
        {
            ReadPlayback(JsonData::Object(object, "playback", context), phase.Playback, isAllRequired, context + ".playback");
        }
    }

    void ReadActionEvents(const Json& object, LucianActionSettings& action, const std::string& context)
    {
        if (!object.contains("events")) return;
        const Json& events = object["events"];
        const std::string eventsContext = context + ".events";
        if (!events.is_array())
        {
            JsonData::Fail(eventsContext, "expected an array.");
        }
        action.Events.clear();
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const Json& entry = events[i];
            const std::string entryContext = eventsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"name", "phase", "atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio", "repeat", "offset"}, false, entryContext);
            if (!entry.contains("name"))
            {
                JsonData::Fail(entryContext + ".name", "is required.");
            }
            LucianActionEventDefinition event;
            JsonData::Read(entry, "name", event.Name, entryContext);
            constexpr const char* timeKeys[] = {"atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio"};
            int count = 0;
            for (int index = 0; index < 4; ++index)
            {
                if (!entry.contains(timeKeys[index]))
                {
                    continue;
                }
                ++count;
                event.TimeBasis = static_cast<LucianEventTime>(index);
                JsonData::Read(entry, timeKeys[index], event.Time, entryContext);
            }
            if (count != 1)
            {
                JsonData::Fail(entryContext, "requires exactly one of atActionRatio, atPhaseRatio, atPhaseSeconds or atClipRatio.");
            }
            const bool isActionRatio = event.TimeBasis == LucianEventTime::ActionRatio;
            if (isActionRatio == entry.contains("phase"))
            {
                JsonData::Fail(entryContext + ".phase", "must be omitted for atActionRatio and is required for other time bases.");
            }
            const bool isClipRatio = event.TimeBasis == LucianEventTime::ClipRatio;
            if (isClipRatio != entry.contains("repeat"))
            {
                JsonData::Fail(entryContext + ".repeat", "is required only for atClipRatio (once or eachLoop).");
            }
            JsonData::ReadEnum(entry, "repeat", event.Repeat, {{"once", LucianEventRepeat::Once}, {"eachLoop", LucianEventRepeat::EachLoop}}, entryContext);
            if (event.Name.starts_with("Effect:"))
            {
                if (!entry.contains("offset"))
                {
                    JsonData::Fail(entryContext + ".offset", "is required for Effect events.");
                }
                JsonData::Read(entry, "offset", event.Offset, entryContext);
            }
            else if (entry.contains("offset"))
            {
                JsonData::Fail(entryContext + ".offset", "is only valid for Effect events.");
            }
            if (entry.contains("phase"))
            {
                LucianPhase phase = LucianPhase::Main;
                JsonData::ReadEnum(entry, "phase", phase, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing},
                    {"Charge", LucianPhase::Charge}}, entryContext);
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
        if (!windows.is_array())
        {
            JsonData::Fail(windowsContext, "expected an array.");
        }
        action.CancelWindows.clear();
        for (std::size_t i = 0; i < windows.size(); ++i)
        {
            const Json& entry = windows[i];
            const std::string entryContext = windowsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"targets", "phase", "startPhaseRatio", "endPhaseRatio", "startActionRatio",
                "endActionRatio"}, false, entryContext);
            // phase を書けばその段階の比率、書かなければ動作全体の比率で範囲を書く。
            const bool isPhasePresent = entry.contains("phase");
            const char* startKey = isPhasePresent ? "startPhaseRatio" : "startActionRatio";
            const char* endKey = isPhasePresent ? "endPhaseRatio" : "endActionRatio";
            for (const char* key : {"targets", startKey, endKey})
                if (!entry.contains(key))
                {
                    JsonData::Fail(entryContext + "." + key, "is required.");
                }
            for (const char* key : {"startPhaseRatio", "endPhaseRatio", "startActionRatio", "endActionRatio"})
            {
                if (std::string_view(key) == startKey || std::string_view(key) == endKey || !entry.contains(key))
                {
                    continue;
                }
                JsonData::Fail(entryContext + "." + key, isPhasePresent ? "is not used with phase; use startPhaseRatio and endPhaseRatio." :
                    "requires phase; without phase use startActionRatio and endActionRatio.");
            }
            LucianActionCancelWindowSettings window;
            const Json& targets = entry["targets"];
            if (!targets.is_array() || targets.empty())
            {
                JsonData::Fail(entryContext + ".targets", "expected a non-empty array.");
            }
            for (std::size_t j = 0; j < targets.size(); ++j)
            {
                const std::string targetContext = entryContext + ".targets[" + std::to_string(j) + "]";
                if (!targets[j].is_string())
                {
                    JsonData::Fail(targetContext, "expected an action name.");
                }
                const std::string name = targets[j].get<std::string>();
                if (name == "DashForward")
                {
                    window.Targets.push_back(LucianActionState::DashForward);
                }
                else if (name == "DashBackward")
                {
                    window.Targets.push_back(LucianActionState::DashBackward);
                }
                else if (name == "JumpStart")
                {
                    window.Targets.push_back(LucianActionState::JumpStart);
                }
                else
                {
                    JsonData::Fail(targetContext, "expected DashForward, DashBackward or JumpStart.");
                }
            }
            if (entry.contains("phase"))
            {
                LucianPhase phase = LucianPhase::Main;
                JsonData::ReadEnum(entry, "phase", phase, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing},
                    {"Charge", LucianPhase::Charge}}, entryContext);
                window.Phase = phase;
            }
            JsonData::Read(entry, startKey, window.StartProgress, entryContext);
            JsonData::Read(entry, endKey, window.EndProgress, entryContext);
            action.CancelWindows.push_back(std::move(window));
        }
    }

    // 溜め段階を放したときの攻撃。各段階は動作の attack からの差分だけを書く。
    void ReadChargeLevels(const Json& object, LucianActionSettings& action, const std::string& context)
    {
        if (!object.contains("chargeLevels")) return;
        const Json& levels = object["chargeLevels"];
        const std::string levelsContext = context + ".chargeLevels";
        if (!levels.is_array())
        {
            JsonData::Fail(levelsContext, "expected an array.");
        }
        action.ChargeLevels.clear();
        for (std::size_t i = 0; i < levels.size(); ++i)
        {
            const Json& entry = levels[i];
            const std::string entryContext = levelsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"minSeconds", "attack"}, true, entryContext);
            LucianChargeLevelSettings level;
            level.Attack = action.Attack;
            JsonData::Read(entry, "minSeconds", level.MinSeconds, entryContext);
            const float previous = (action.ChargeLevels.empty()) ? 0.0f : action.ChargeLevels.back().MinSeconds;
            if (!(level.MinSeconds > previous))
            {
                JsonData::Fail(entryContext + ".minSeconds", "must be greater than 0 and the previous level.");
            }
            AttackSettingsLoader::Read(JsonData::Object(entry, "attack", entryContext), level.Attack, false, entryContext + ".attack");
            if (!level.Attack.IsValid())
            {
                JsonData::Fail(entryContext + ".attack", "contains values outside the allowed ranges.");
            }
            action.ChargeLevels.push_back(level);
        }
    }

    // requireAll は defaults 用。各動作は差分だけを書く。
    void ReadAction(const Json& object, LucianActionSettings& action, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"attackHitboxCenter", "attackHitboxRadius", "attack", "startSpeed", "maxSpeed",
            "acceleration", "deceleration", "turnDegreesPerSecond", "minimumTurnSpeedScale",
            "accelerationSeconds", "decelerationSeconds",
            "timeoutSeconds", "directionMemorySeconds",
            "directionDot", "turnSeconds", "comboInputLeadSeconds", "comboGateActionRatio",
            "jumpVelocity", "inputBufferSeconds", "events", "cancelWindows", "chargeLevels"}, isAllRequired, context);
        JsonData::Read(object, "attackHitboxCenter", action.AttackHitboxCenter, context);
        JsonData::Read(object, "attackHitboxRadius", action.AttackHitboxRadius, context);
        if (object.contains("attack"))
        {
            AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), action.Attack, isAllRequired, context + ".attack");
        }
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
        JsonData::Read(object, "comboGateActionRatio", action.ComboGate, context);
        JsonData::Read(object, "jumpVelocity", action.JumpVelocity, context);
        JsonData::Read(object, "inputBufferSeconds", action.InputBufferSeconds, context);
        ReadActionEvents(object, action, context);
        ReadCancelWindows(object, action, context);
        ReadChargeLevels(object, action, context);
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
            {
                JsonData::Fail(actionContext + ".phases", "expected a non-empty array.");
            }
            for (std::size_t index = 0; index < entry["phases"].size(); ++index)
            {
                Json phaseJson = entry["phases"][index];
                const std::string phaseContext = actionContext + ".phases[" + std::to_string(index) + "]";
                JsonData::RequireObject(phaseJson, phaseContext);
                for (const char* key : {"name", "animation", "end"})
                    if (!phaseJson.contains(key))
                    {
                        JsonData::Fail(phaseContext + "." + key, "is required.");
                    }
                LucianActionPhaseSettings phase = phaseDefaults;
                JsonData::ReadEnum(phaseJson, "name", phase.Name, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing},
                    {"Charge", LucianPhase::Charge}}, phaseContext);
                std::string animationName;
                JsonData::Read(phaseJson, "animation", animationName, phaseContext);
                phase.Animation = LucianAnimationState::Count;
                for (std::size_t i = 0; i < kAnimations.size(); ++i)
                    if (animationName == kAnimations[i].first)
                    {
                        phase.Animation = static_cast<LucianAnimationState>(i);
                    }
                if (phase.Animation == LucianAnimationState::Count)
                {
                    JsonData::Fail(phaseContext + ".animation", "unknown animation.");
                }
                JsonData::ReadEnum(phaseJson, "end", phase.End, {{"Animation", LucianPhaseEnd::Animation}, {"Time", LucianPhaseEnd::Time},
                    {"Input", LucianPhaseEnd::Input}, {"Grounded", LucianPhaseEnd::Grounded}, {"TimeAndHold", LucianPhaseEnd::TimeAndHold},
                    {"Hold", LucianPhaseEnd::Hold}}, phaseContext);
                phaseJson.erase("name"); phaseJson.erase("animation"); phaseJson.erase("end");
                ReadPhaseValues(phaseJson, phase, false, phaseContext);
                if (!phase.IsValid())
                {
                    JsonData::Fail(phaseContext, "invalid duration, movement range or playback.");
                }
                action.Phases.push_back(phase);
            }
            entry.erase("phases");
            ReadAction(entry, action, false, actionContext);
            for (std::size_t i = 0; i < action.Events.size(); ++i)
                if (!action.Events[i].IsValid(action.Phases))
                {
                    JsonData::Fail(actionContext + ".events[" + std::to_string(i) + "]",
                        "invalid name, phase or time basis; ratios require fixed durations, clip positions must be in the playback range, and phase seconds must be nonnegative.");
                }
            for (std::size_t i = 0; i < action.CancelWindows.size(); ++i)
                if (!action.CancelWindows[i].IsValid(action.Phases))
                {
                    JsonData::Fail(actionContext + ".cancelWindows[" + std::to_string(i) + "]",
                        "invalid targets, phase or ratio range; startActionRatio needs every phase to be timed, and indefinite "
                        "phases only allow the full phase (startPhaseRatio 0 to endPhaseRatio 1).");
                }
            const bool isHoldPhasePresent = std::any_of(action.Phases.begin(), action.Phases.end(),
                [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
            if (!action.ChargeLevels.empty() && !isHoldPhasePresent)
            {
                JsonData::Fail(actionContext + ".chargeLevels", "requires a phase that ends with Hold.");
            }
        }
        if (!result.IsValid())
        {
            JsonData::Fail(actionsContext, "contains values outside the allowed ranges.");
        }
        std::string eventError;
        if (!LucianDataLoader::ValidateEventResources(result, eventError))
        {
            JsonData::Fail(actionsContext, eventError);
        }
        return result;
    }

    void ReadAnimation(const Json& object, LucianAnimationDefinition& animation, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"animationFile", "loop", "footIKEnabled", "footIKSearchDown",
            "footIKContactRange", "modelYawOffsetDegrees"}, isAllRequired, context);
        JsonData::Read(object, "animationFile", animation.AnimationFile, context);
        JsonData::Read(object, "loop", animation.IsLooping, context);
        JsonData::Read(object, "footIKEnabled", animation.IsFootIKEnabled, context);
        JsonData::Read(object, "footIKSearchDown", animation.FootIKSearchDown, context);
        JsonData::Read(object, "footIKContactRange", animation.FootIKContactRange, context);
        JsonData::Read(object, "modelYawOffsetDegrees", animation.ModelYawOffsetDegrees, context);
    }
}

namespace
{
    LucianCharacterData DecodeCharacter(const Json& document)
    {
        const std::string context = LucianDataLoader::kCharacterPath;
        // 5 で全イベントを actions.events へ統合し、時間基準を明示した。
        JsonData::RequireFormatVersion(document, 5, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "movement", "footIK", "skirt", "sword", "drone",
            "actionDefaults", "phaseDefaults", "actions", "lockOn", "justEvade"}, true, context);
        LucianCharacterData data;
        JsonData::Read(document, "maxHealth", data.MaxHealth, context);
        if (data.MaxHealth <= 0)
        {
            JsonData::Fail(context + ".maxHealth", "must be positive.");
        }

        const Json& movement = JsonData::Object(document, "movement", context);
        JsonData::CheckKeys(movement, {"gravity", "bodyPushWeight"}, true, context + ".movement");
        JsonData::Read(movement, "gravity", data.Movement.Gravity, context + ".movement");
        JsonData::Read(movement, "bodyPushWeight", data.Movement.BodyPushWeight, context + ".movement");
        if (data.Movement.BodyPushWeight < 0.0f)
        {
            JsonData::Fail(context + ".movement.bodyPushWeight", "must not be negative.");
        }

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
        const auto requireFoot = [&footContext](bool isValid, const char* key, const char* message)
        {
            if (!isValid)
            {
                JsonData::Fail(footContext + "." + key, message);
            }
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
        if (!footIK.IsValid())
        {
            JsonData::Fail(footContext, "contains values outside the allowed ranges.");
        }

        const std::string skirtContext = context + ".skirt";
        const Json& skirt = JsonData::Object(document, "skirt", context);
        JsonData::CheckKeys(skirt, {"thighRadius", "calfRadius", "legMargin", "followStrength", "damping", "gravity",
            "edgeStiffness", "maxDisplacement", "maxSpeed", "resetDistance"}, true, skirtContext);
        JsonData::Read(skirt, "thighRadius", data.Skirt.ThighRadius, skirtContext);
        JsonData::Read(skirt, "calfRadius", data.Skirt.CalfRadius, skirtContext);
        JsonData::Read(skirt, "legMargin", data.Skirt.LegMargin, skirtContext);
        if (data.Skirt.ThighRadius <= 0.0f || data.Skirt.CalfRadius <= 0.0f || data.Skirt.LegMargin < 0.0f)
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
        JsonData::CheckKeys(drone, {"offset", "followSpeed", "rotationSpeed", "displayDiameter", "orbitDistance2D", "orbitHeight2D", "shooting"}, true, droneContext);
        JsonData::Read(drone, "offset", data.Drone.Offset, droneContext);
        JsonData::Read(drone, "followSpeed", data.Drone.FollowSpeed, droneContext);
        JsonData::Read(drone, "rotationSpeed", data.Drone.RotationSpeed, droneContext);
        JsonData::Read(drone, "displayDiameter", data.Drone.DisplayDiameter, droneContext);
        JsonData::Read(drone, "orbitDistance2D", data.Drone.OrbitDistance2D, droneContext);
        JsonData::Read(drone, "orbitHeight2D", data.Drone.OrbitHeight2D, droneContext);
        if (data.Drone.OrbitDistance2D <= 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitDistance2D", "must be positive.");
        }
        if (data.Drone.OrbitHeight2D < 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitHeight2D", "must not be negative.");
        }

        const std::string shootingContext = droneContext + ".shooting";
        const Json& shooting = JsonData::Object(drone, "shooting", droneContext);
        JsonData::CheckKeys(shooting, {"intervalSeconds", "projectileSpeed", "projectileLifetimeSeconds",
            "projectileRadius", "aimRayDistance", "muzzleOffset", "projectileDiffuse", "projectileEmission", "attack"},
            true, shootingContext);
        LucianDroneShootingSettings& settings = data.Drone.Shooting;
        JsonData::Read(shooting, "intervalSeconds", settings.IntervalSeconds, shootingContext);
        JsonData::Read(shooting, "projectileSpeed", settings.ProjectileSpeed, shootingContext);
        JsonData::Read(shooting, "projectileLifetimeSeconds", settings.ProjectileLifetimeSeconds, shootingContext);
        JsonData::Read(shooting, "projectileRadius", settings.ProjectileRadius, shootingContext);
        JsonData::Read(shooting, "aimRayDistance", settings.AimRayDistance, shootingContext);
        JsonData::Read(shooting, "muzzleOffset", settings.MuzzleOffset, shootingContext);
        JsonData::Read(shooting, "projectileDiffuse", settings.ProjectileDiffuse, shootingContext);
        JsonData::Read(shooting, "projectileEmission", settings.ProjectileEmission, shootingContext);
        if (settings.IntervalSeconds <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".intervalSeconds", "must be positive.");
        }
        if (settings.ProjectileSpeed <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".projectileSpeed", "must be positive.");
        }
        if (settings.ProjectileLifetimeSeconds <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".projectileLifetimeSeconds", "must be positive.");
        }
        if (settings.ProjectileRadius <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".projectileRadius", "must be positive.");
        }
        if (settings.AimRayDistance <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".aimRayDistance", "must be positive.");
        }
        if (JsonData::HasNegativeComponent(settings.ProjectileDiffuse))
        {
            JsonData::Fail(shootingContext + ".projectileDiffuse", "must not be negative.");
        }
        if (JsonData::HasNegativeComponent(settings.ProjectileEmission))
        {
            JsonData::Fail(shootingContext + ".projectileEmission", "must not be negative.");
        }
        AttackSettingsLoader::Read(JsonData::Object(shooting, "attack", shootingContext), settings.Attack, true, shootingContext + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Ranged)
        {
            JsonData::Fail(shootingContext + ".attack", "must be valid with type Ranged.");
        }

        const std::string justContext = context + ".justEvade";
        const Json& just = JsonData::Object(document, "justEvade", context);
        JsonData::CheckKeys(just, {"radiusScale", "messageSeconds", "messageFontSize", "messageTopRatio"}, true, justContext);
        JsonData::Read(just, "radiusScale", data.JustEvade.RadiusScale, justContext);
        JsonData::Read(just, "messageSeconds", data.JustEvade.MessageSeconds, justContext);
        JsonData::Read(just, "messageFontSize", data.JustEvade.MessageFontSize, justContext);
        JsonData::Read(just, "messageTopRatio", data.JustEvade.MessageTopRatio, justContext);
        if (data.JustEvade.RadiusScale <= 0.0f)
        {
            JsonData::Fail(justContext + ".radiusScale", "must be positive.");
        }
        if (data.JustEvade.MessageSeconds < 0.0f)
        {
            JsonData::Fail(justContext + ".messageSeconds", "must not be negative.");
        }
        if (data.JustEvade.MessageFontSize <= 0.0f)
        {
            JsonData::Fail(justContext + ".messageFontSize", "must be positive.");
        }
        if (data.JustEvade.MessageTopRatio < 0.0f || data.JustEvade.MessageTopRatio > 1.0f)
        {
            JsonData::Fail(justContext + ".messageTopRatio", "must be between 0 and 1.");
        }

        const std::string lockContext = context + ".lockOn";
        const Json& lockOn = JsonData::Object(document, "lockOn", context);
        JsonData::CheckKeys(lockOn, {"acquireDistance", "releaseDistance", "lockLookSpeed", "unlockLookSpeed",
            "nearLookDistance", "farLookDistance", "armYawSpeed", "minArmLength", "maxArmLength",
            "armDistanceScale", "armLengthSpeed", "switchStickDeadZone"},
            true, lockContext);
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

        CameraLockFramingSettings& framing = data.LockOn.CameraFraming;
        JsonData::Read(lockOn, "nearLookDistance", framing.NearLookDistance, lockContext);
        JsonData::Read(lockOn, "farLookDistance", framing.FarLookDistance, lockContext);
        JsonData::Read(lockOn, "armYawSpeed", framing.ArmYawSpeed, lockContext);
        JsonData::Read(lockOn, "minArmLength", framing.MinArmLength, lockContext);
        JsonData::Read(lockOn, "maxArmLength", framing.MaxArmLength, lockContext);
        JsonData::Read(lockOn, "armDistanceScale", framing.ArmDistanceScale, lockContext);
        JsonData::Read(lockOn, "armLengthSpeed", framing.ArmLengthSpeed, lockContext);
        JsonData::Read(lockOn, "lockLookSpeed", framing.LockLookSpeed, lockContext);
        JsonData::Read(lockOn, "unlockLookSpeed", framing.UnlockLookSpeed, lockContext);
        if (framing.NearLookDistance < 0.0f)
        {
            JsonData::Fail(lockContext + ".nearLookDistance", "must not be negative.");
        }
        if (framing.FarLookDistance <= framing.NearLookDistance)
        {
            JsonData::Fail(lockContext + ".farLookDistance", "must be greater than nearLookDistance.");
        }
        if (framing.ArmYawSpeed <= 0.0f)
        {
            JsonData::Fail(lockContext + ".armYawSpeed", "must be positive.");
        }
        if (framing.MinArmLength <= 0.0f)
        {
            JsonData::Fail(lockContext + ".minArmLength", "must be positive.");
        }
        if (framing.MaxArmLength < framing.MinArmLength)
        {
            JsonData::Fail(lockContext + ".maxArmLength", "must be at least minArmLength.");
        }
        if (framing.ArmDistanceScale < 0.0f)
        {
            JsonData::Fail(lockContext + ".armDistanceScale", "must not be negative.");
        }
        if (framing.ArmLengthSpeed <= 0.0f)
        {
            JsonData::Fail(lockContext + ".armLengthSpeed", "must be positive.");
        }
        if (framing.LockLookSpeed <= 0.0f)
        {
            JsonData::Fail(lockContext + ".lockLookSpeed", "must be positive.");
        }
        if (framing.UnlockLookSpeed <= 0.0f)
        {
            JsonData::Fail(lockContext + ".unlockLookSpeed", "must be positive.");
        }

        data.Actions = ReadActions(document, context);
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
    LucianAnimationDefinitionSet DecodeAnimations(const Json& document)
    {
        const std::string context = LucianDataLoader::kAnimationPath;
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
            if (!animation.IsValid())
            {
                JsonData::Fail(entryContext, "contains values outside the allowed ranges.");
            }
        }
        return result;
    }
}

bool LucianDataLoader::LoadAnimations(LucianAnimationDefinitionSet& outAnimations, std::string& error)
{
    error.clear();
    try
    {
        outAnimations = DecodeAnimations(JsonData::LoadAsset(kAnimationPath));
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

#if defined(_DEBUG)
namespace
{
    using OrderedJson = nlohmann::ordered_json;
    constexpr const char* kPhaseNames[] = {"Main", "Recovery", "Rise", "Hover", "Fall", "Landing", "Charge"};
    constexpr const char* kEndNames[] = {"Animation", "Time", "Grounded", "Input", "TimeAndHold", "Hold"};

    OrderedJson WriteAttack(const AttackSettings& value)
    {
        OrderedJson result = OrderedJson::object();
        result["damage"] = value.Damage;
        result["knockbackSpeed"] = JsonData::Number(value.KnockbackSpeed);
        result["launchSpeed"] = JsonData::Number(value.LaunchSpeed);
        result["knockbackSeconds"] = JsonData::Number(value.KnockbackSeconds);
        result["shakeDistance"] = JsonData::Number(value.ShakeDistance);
        result["shakeSeconds"] = JsonData::Number(value.ShakeSeconds);
        result["type"] = (value.Type == AttackType::Melee) ? "Melee" : "Ranged";
        constexpr const char* strengths[] = {"None", "Light", "Medium", "Heavy"};
        result["strength"] = strengths[static_cast<int>(value.Strength)];
        return result;
    }

    OrderedJson WritePhase(const LucianActionPhaseSettings& value)
    {
        OrderedJson result = OrderedJson::object();
        result["name"] = kPhaseNames[static_cast<int>(value.Name)];
        result["animation"] = kAnimations[static_cast<std::size_t>(value.Animation)].first;
        result["end"] = kEndNames[static_cast<int>(value.End)];
        result["durationSeconds"] = JsonData::Number(value.DurationSeconds);
        result["moveCancelTailSeconds"] = JsonData::Number(value.MoveCancelTailSeconds);
        result["allowLedgeFall"] = value.IsLedgeFallAllowed;
        result["forwardDistance"] = JsonData::Number(value.ForwardDistance);
        result["moveStartClipRatio"] = JsonData::Number(value.MoveStartNormalizedTime);
        result["moveEndClipRatio"] = JsonData::Number(value.MoveEndNormalizedTime);
        result["riseHeight"] = JsonData::Number(value.RiseHeight);
        result["fallSpeed"] = JsonData::Number(value.FallSpeed);
        OrderedJson playback = OrderedJson::object();
        playback["playbackSpeed"] = JsonData::Number(value.Playback.PlaybackSpeed);
        playback["startClipRatio"] = JsonData::Number(value.Playback.StartNormalizedTime);
        playback["holdClipRatio"] = JsonData::Number(value.Playback.HoldNormalizedTime);
        result["playback"] = std::move(playback);
        return result;
    }

    OrderedJson WriteAction(const LucianActionSettings& value)
    {
        OrderedJson result = OrderedJson::object();
        result["attackHitboxCenter"] = OrderedJson::array({JsonData::Number(value.AttackHitboxCenter.x), JsonData::Number(value.AttackHitboxCenter.y), JsonData::Number(value.AttackHitboxCenter.z)});
        result["attackHitboxRadius"] = JsonData::Number(value.AttackHitboxRadius);
        result["startSpeed"] = JsonData::Number(value.StartSpeed);
        result["maxSpeed"] = JsonData::Number(value.MaxSpeed);
        result["acceleration"] = JsonData::Number(value.Acceleration);
        result["deceleration"] = JsonData::Number(value.Deceleration);
        result["turnDegreesPerSecond"] = JsonData::Number(value.TurnDegreesPerSecond);
        result["minimumTurnSpeedScale"] = JsonData::Number(value.MinimumTurnSpeedScale);
        result["accelerationSeconds"] = JsonData::Number(value.AccelerationSeconds);
        result["decelerationSeconds"] = JsonData::Number(value.DecelerationSeconds);
        result["timeoutSeconds"] = JsonData::Number(value.TimeoutSeconds);
        result["directionMemorySeconds"] = JsonData::Number(value.DirectionMemorySeconds);
        result["directionDot"] = JsonData::Number(value.DirectionDot);
        result["turnSeconds"] = JsonData::Number(value.TurnSeconds);
        result["comboInputLeadSeconds"] = JsonData::Number(value.ComboInputLeadSeconds);
        result["comboGateActionRatio"] = JsonData::Number(value.ComboGate);
        result["jumpVelocity"] = JsonData::Number(value.JumpVelocity);
        result["inputBufferSeconds"] = JsonData::Number(value.InputBufferSeconds);
        result["attack"] = WriteAttack(value.Attack);
        result["events"] = OrderedJson::array();
        for (const LucianActionEventDefinition& event : value.Events)
        {
            OrderedJson entry{{"name", event.Name}};
            if (event.Phase)
            {
                entry["phase"] = kPhaseNames[static_cast<int>(*event.Phase)];
            }
            constexpr const char* timeKeys[] = {"atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio"};
            entry[timeKeys[static_cast<int>(event.TimeBasis)]] = JsonData::Number(event.Time);
            if (event.TimeBasis == LucianEventTime::ClipRatio)
            {
                entry["repeat"] = (event.Repeat == LucianEventRepeat::EachLoop) ? "eachLoop" : "once";
            }
            if (event.Name.starts_with("Effect:"))
            {
                entry["offset"] = {JsonData::Number(event.Offset.x), JsonData::Number(event.Offset.y), JsonData::Number(event.Offset.z)};
            }
            result["events"].push_back(std::move(entry));
        }
        result["cancelWindows"] = OrderedJson::array();
        for (const LucianActionCancelWindowSettings& window : value.CancelWindows)
        {
            OrderedJson entry{{"targets", OrderedJson::array()}};
            for (LucianActionState target : window.Targets)
            {
                const char* name = (target == LucianActionState::DashForward) ? "DashForward" :
                    ((target == LucianActionState::DashBackward) ? "DashBackward" : "JumpStart");
                entry["targets"].push_back(name);
            }
            if (window.Phase)
            {
                entry["phase"] = kPhaseNames[static_cast<int>(*window.Phase)];
            }
            entry[window.Phase ? "startPhaseRatio" : "startActionRatio"] = JsonData::Number(window.StartProgress);
            entry[window.Phase ? "endPhaseRatio" : "endActionRatio"] = JsonData::Number(window.EndProgress);
            result["cancelWindows"].push_back(std::move(entry));
        }
        result["chargeLevels"] = OrderedJson::array();
        for (const LucianChargeLevelSettings& level : value.ChargeLevels)
            result["chargeLevels"].push_back({{"minSeconds", JsonData::Number(level.MinSeconds)}, {"attack", WriteAttack(level.Attack)}});
        result["phases"] = OrderedJson::array();
        for (const LucianActionPhaseSettings& phase : value.Phases) result["phases"].push_back(WritePhase(phase));
        return result;
    }

    OrderedJson WriteAnimation(const LucianAnimationDefinition& value)
    {
        OrderedJson result = OrderedJson::object();
        result["animationFile"] = value.AnimationFile;
        result["loop"] = value.IsLooping;
        result["footIKEnabled"] = value.IsFootIKEnabled;
        result["footIKSearchDown"] = JsonData::Number(value.FootIKSearchDown);
        result["footIKContactRange"] = JsonData::Number(value.FootIKContactRange);
        result["modelYawOffsetDegrees"] = JsonData::Number(value.ModelYawOffsetDegrees);
        return result;
    }

    // defaults はそのまま残し、各項目には差分だけを保存する。配列は順序と要素数を保つ。
    void RemoveDefaults(OrderedJson& entry, const OrderedJson& defaults)
    {
        for (OrderedJson::iterator it = entry.begin(); it != entry.end();)
        {
            if (!defaults.contains(it.key()))
            {
                ++it;
                continue;
            }
            const OrderedJson& defaultValue = defaults.at(it.key());
            if (it.value().is_object() && defaultValue.is_object())
            {
                RemoveDefaults(it.value(), defaultValue);
                if (it.value().empty())
                {
                    it = entry.erase(it);
                    continue;
                }
            }
            else if (it.value() == defaultValue)
            {
                it = entry.erase(it);
                continue;
            }
            ++it;
        }
    }

    std::filesystem::path ResolveSettingsPath(const char* path)
    {
        std::string resolved, error;
        if (!ResourceManager::ResolvePath(path, resolved, error))
        {
            throw std::runtime_error(error);
        }
        return std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
    }
}

bool LucianDataLoader::SaveActions(const LucianActionSettingsSet& actions, std::string& error)
{
    error.clear();
    try
    {
        if (!actions.IsValid())
        {
            JsonData::Fail("actions", "invalid action settings.");
        }
        const std::filesystem::path path = ResolveSettingsPath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        for (const auto& [name, member] : kActions)
        {
            OrderedJson entry = WriteAction(actions.*member);
            for (OrderedJson& phase : entry["phases"]) RemoveDefaults(phase, document["phaseDefaults"]);
            RemoveDefaults(entry, document["actionDefaults"]);
            document["actions"][name] = std::move(entry);
        }
        const LucianCharacterData decoded = DecodeCharacter(document);
        const LucianAnimationDefinitionSet animations = DecodeAnimations(JsonData::LoadAsset(kAnimationPath));
        if (!decoded.Actions.IsCompatible(animations))
        {
            JsonData::Fail("actions", "incompatible with saved animations; save compatible animation settings first.");
        }
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveAnimations(const LucianAnimationDefinitionSet& animations, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = ResolveSettingsPath(kAnimationPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeAnimations(document);
        for (const auto& [name, member] : kAnimations)
        {
            if (!(animations.*member).IsValid())
            {
                JsonData::Fail(std::string("animations.") + name, "invalid animation settings.");
            }
            OrderedJson entry = WriteAnimation(animations.*member);
            RemoveDefaults(entry, document["defaults"]);
            document["animations"][name] = std::move(entry);
        }
        const LucianAnimationDefinitionSet decoded = DecodeAnimations(document);
        const LucianCharacterData character = DecodeCharacter(JsonData::LoadAsset(kCharacterPath));
        if (!character.Actions.IsCompatible(decoded))
        {
            JsonData::Fail("animations", "incompatible with saved actions; save compatible action settings first.");
        }
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
#endif

bool LucianDataLoader::ValidateEventResources(const LucianActionSettingsSet& actions, std::string& error)
{
    error.clear();
    std::vector<SoundDefinition> sounds;
    if (!SoundDefinitionsLoader::Load(sounds, error)) return false;
    for (const auto& [name, member] : kActions)
    {
        const LucianActionSettings& action = actions.*member;
        for (std::size_t index = 0; index < action.Events.size(); ++index)
        {
            const LucianActionEventDefinition& event = action.Events[index];
            const std::string context = std::string(name) + ".events[" + std::to_string(index) + "].name: ";
            if (event.Name.starts_with("Sound:"))
            {
                const std::vector<SoundDefinition>::iterator found = std::find_if(sounds.begin(), sounds.end(), [&event](const SoundDefinition& sound) { return sound.Name == event.Name.substr(6); });
                if (found == sounds.end())
                {
                    error = context + "unknown " + event.Name;
                    return false;
                }
                if (found->Settings.Category == SoundCategory::BGM || (found->Settings.IsLooping && event.Repeat == LucianEventRepeat::EachLoop))
                {
                    error = context + "action sounds must be SE; a looping sound uses repeat once.";
                    return false;
                }
            }
            else if (event.Name.starts_with("Effect:"))
            {
                ParticleEffectData effect;
                if (!ParticleEffectPresets::Load(event.Name.substr(7), effect, error))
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
    }
    return true;
}
