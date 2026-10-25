#include "LucianDataLoader.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string_view>
#include <utility>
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
    void ReadPlayback(const Json& object, LucianPlaybackSettings& playback, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"playbackSpeed", "startClipRatio", "holdClipRatio"},
            requireAll, context);
        JsonData::Read(object, "playbackSpeed", playback.PlaybackSpeed, context);
        JsonData::Read(object, "startClipRatio", playback.StartNormalizedTime, context);
        JsonData::Read(object, "holdClipRatio", playback.HoldNormalizedTime, context);
        if (!playback.IsValid()) JsonData::Fail(context, "playbackSpeed must be positive, and startClipRatio must be less than holdClipRatio within 0 to 1.");
    }

    // 段階が始める粒子効果。開始は進度か秒数のどちらか一つで書く。
    void ReadPhaseEffects(const Json& object, LucianActionPhaseSettings& phase, const std::string& context)
    {
        if (!object.contains("effects")) return;
        const Json& effects = object["effects"];
        const std::string effectsContext = context + ".effects";
        if (!effects.is_array()) JsonData::Fail(effectsContext, "expected an array.");
        phase.Effects.clear();
        for (std::size_t i = 0; i < effects.size(); ++i)
        {
            const Json& entry = effects[i];
            const std::string entryContext = effectsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"effect", "atPhaseRatio", "atSeconds", "offset"}, false, entryContext);
            for (const char* key : {"effect", "offset"})
                if (!entry.contains(key)) JsonData::Fail(entryContext + "." + key, "is required.");
            if (entry.contains("atPhaseRatio") == entry.contains("atSeconds"))
                JsonData::Fail(entryContext, "requires exactly one of atPhaseRatio or atSeconds.");
            LucianPhaseEffectSettings effect;
            JsonData::Read(entry, "effect", effect.Effect, entryContext);
            JsonData::Read(entry, "atPhaseRatio", effect.Progress, entryContext);
            JsonData::Read(entry, "offset", effect.Offset, entryContext);
            if (effect.Effect.empty()) JsonData::Fail(entryContext + ".effect", "must not be empty.");
            if (effect.Progress < 0.0f || effect.Progress > 1.0f)
                JsonData::Fail(entryContext + ".atPhaseRatio", "must be within 0 to 1.");
            if (entry.contains("atSeconds"))
            {
                float seconds = 0.0f;
                JsonData::Read(entry, "atSeconds", seconds, entryContext);
                if (seconds <= 0.0f) JsonData::Fail(entryContext + ".atSeconds", "must be greater than 0.");
                effect.Seconds = seconds;
            }
            phase.Effects.push_back(std::move(effect));
        }
    }

    void ReadPhaseValues(const Json& object, LucianActionPhaseSettings& phase, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"durationSeconds", "moveCancelTailSeconds", "allowLedgeFall", "forwardDistance",
            "moveStartClipRatio", "moveEndClipRatio", "riseHeight", "fallSpeed", "playback", "effects"}, requireAll, context);
        JsonData::Read(object, "durationSeconds", phase.DurationSeconds, context);
        JsonData::Read(object, "moveCancelTailSeconds", phase.MoveCancelTailSeconds, context);
        JsonData::Read(object, "allowLedgeFall", phase.AllowLedgeFall, context);
        JsonData::Read(object, "forwardDistance", phase.ForwardDistance, context);
        JsonData::Read(object, "moveStartClipRatio", phase.MoveStartNormalizedTime, context);
        JsonData::Read(object, "moveEndClipRatio", phase.MoveEndNormalizedTime, context);
        JsonData::Read(object, "riseHeight", phase.RiseHeight, context);
        JsonData::Read(object, "fallSpeed", phase.FallSpeed, context);
        if (object.contains("playback")) ReadPlayback(JsonData::Object(object, "playback", context), phase.Playback, requireAll, context + ".playback");
        ReadPhaseEffects(object, phase, context);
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
            JsonData::CheckKeys(entry, {"name", "phase", "atPhaseRatio", "atActionRatio", "atSeconds"}, false, entryContext);
            if (!entry.contains("name")) JsonData::Fail(entryContext + ".name", "is required.");
            // 時刻は段階の比率・動作全体の比率・段階内の秒数のどれか一つで書く。動作全体の比率だけは phase を書かない。
            const int timeKeys = static_cast<int>(entry.contains("atPhaseRatio")) +
                static_cast<int>(entry.contains("atActionRatio")) + static_cast<int>(entry.contains("atSeconds"));
            if (timeKeys != 1) JsonData::Fail(entryContext, "requires exactly one of atPhaseRatio, atActionRatio or atSeconds.");
            const bool actionRatio = entry.contains("atActionRatio");
            if (actionRatio && entry.contains("phase"))
                JsonData::Fail(entryContext + ".phase", "must be omitted with atActionRatio.");
            if (!actionRatio && !entry.contains("phase"))
                JsonData::Fail(entryContext + ".phase", "is required with atPhaseRatio or atSeconds.");
            LucianActionEventDefinition event;
            JsonData::Read(entry, "name", event.Name, entryContext);
            if (event.Name.empty()) JsonData::Fail(entryContext + ".name", "must not be empty.");
            const char* ratioKey = actionRatio ? "atActionRatio" : "atPhaseRatio";
            JsonData::Read(entry, ratioKey, event.Progress, entryContext);
            if (event.Progress < 0.0f || event.Progress > 1.0f)
                JsonData::Fail(entryContext + "." + ratioKey, "must be within 0 to 1.");
            if (entry.contains("atSeconds"))
            {
                float seconds = 0.0f;
                JsonData::Read(entry, "atSeconds", seconds, entryContext);
                if (seconds <= 0.0f) JsonData::Fail(entryContext + ".atSeconds", "must be greater than 0.");
                event.Seconds = seconds;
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
        if (!windows.is_array()) JsonData::Fail(windowsContext, "expected an array.");
        action.CancelWindows.clear();
        for (std::size_t i = 0; i < windows.size(); ++i)
        {
            const Json& entry = windows[i];
            const std::string entryContext = windowsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"targets", "phase", "startPhaseRatio", "endPhaseRatio", "startActionRatio",
                "endActionRatio"}, false, entryContext);
            // phase を書けばその段階の比率、書かなければ動作全体の比率で範囲を書く。
            const bool hasPhase = entry.contains("phase");
            const char* startKey = hasPhase ? "startPhaseRatio" : "startActionRatio";
            const char* endKey = hasPhase ? "endPhaseRatio" : "endActionRatio";
            for (const char* key : {"targets", startKey, endKey})
                if (!entry.contains(key)) JsonData::Fail(entryContext + "." + key, "is required.");
            for (const char* key : {"startPhaseRatio", "endPhaseRatio", "startActionRatio", "endActionRatio"})
            {
                if (std::string_view(key) == startKey || std::string_view(key) == endKey || !entry.contains(key)) continue;
                JsonData::Fail(entryContext + "." + key, hasPhase ? "is not used with phase; use startPhaseRatio and endPhaseRatio." :
                    "requires phase; without phase use startActionRatio and endActionRatio.");
            }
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
        if (!levels.is_array()) JsonData::Fail(levelsContext, "expected an array.");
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
                JsonData::Fail(entryContext + ".minSeconds", "must be greater than 0 and the previous level.");
            AttackSettingsLoader::Read(JsonData::Object(entry, "attack", entryContext), level.Attack, false, entryContext + ".attack");
            if (!level.Attack.IsValid()) JsonData::Fail(entryContext + ".attack", "contains values outside the allowed ranges.");
            action.ChargeLevels.push_back(level);
        }
    }

    // requireAll は defaults 用。各動作は差分だけを書く。
    void ReadAction(const Json& object, LucianActionSettings& action, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"attackHitboxCenter", "attackHitboxRadius", "attack", "startSpeed", "maxSpeed",
            "acceleration", "deceleration", "turnDegreesPerSecond", "minimumTurnSpeedScale",
            "accelerationSeconds", "decelerationSeconds",
            "timeoutSeconds", "directionMemorySeconds",
            "directionDot", "turnSeconds", "comboInputLeadSeconds", "comboGateActionRatio",
            "jumpVelocity", "inputBufferSeconds", "events", "cancelWindows", "chargeLevels"}, requireAll, context);
        JsonData::Read(object, "attackHitboxCenter", action.AttackHitboxCenter, context);
        JsonData::Read(object, "attackHitboxRadius", action.AttackHitboxRadius, context);
        if (object.contains("attack"))
            AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), action.Attack, requireAll, context + ".attack");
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
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing},
                    {"Charge", LucianPhase::Charge}}, phaseContext);
                std::string animationName;
                JsonData::Read(phaseJson, "animation", animationName, phaseContext);
                phase.Animation = LucianAnimationState::Count;
                for (std::size_t i = 0; i < kAnimations.size(); ++i)
                    if (animationName == kAnimations[i].first) phase.Animation = static_cast<LucianAnimationState>(i);
                if (phase.Animation == LucianAnimationState::Count) JsonData::Fail(phaseContext + ".animation", "unknown animation.");
                JsonData::ReadEnum(phaseJson, "end", phase.End, {{"Animation", LucianPhaseEnd::Animation}, {"Time", LucianPhaseEnd::Time},
                    {"Input", LucianPhaseEnd::Input}, {"Grounded", LucianPhaseEnd::Grounded}, {"TimeAndHold", LucianPhaseEnd::TimeAndHold},
                    {"Hold", LucianPhaseEnd::Hold}}, phaseContext);
                phaseJson.erase("name"); phaseJson.erase("animation"); phaseJson.erase("end");
                ReadPhaseValues(phaseJson, phase, false, phaseContext);
                if (!phase.IsValid())
                    JsonData::Fail(phaseContext, "invalid duration, movement range, playback or effects; effects use atPhaseRatio in "
                        "timed phases and atPhaseRatio 0 or atSeconds in indefinite phases.");
                action.Phases.push_back(phase);
            }
            entry.erase("phases");
            ReadAction(entry, action, false, actionContext);
            for (std::size_t i = 0; i < action.Events.size(); ++i)
                if (!action.Events[i].IsValid(action.Phases))
                    JsonData::Fail(actionContext + ".events[" + std::to_string(i) + "]",
                        "invalid phase or time; atActionRatio needs every phase to be timed, indefinite phases only support "
                        "atPhaseRatio 0 or atSeconds, and atSeconds is only for indefinite phases.");
            for (std::size_t i = 0; i < action.CancelWindows.size(); ++i)
                if (!action.CancelWindows[i].IsValid(action.Phases))
                    JsonData::Fail(actionContext + ".cancelWindows[" + std::to_string(i) + "]",
                        "invalid targets, phase or ratio range; startActionRatio needs every phase to be timed, and indefinite "
                        "phases only allow the full phase (startPhaseRatio 0 to endPhaseRatio 1).");
            const bool hasHoldPhase = std::any_of(action.Phases.begin(), action.Phases.end(),
                [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
            if (!action.ChargeLevels.empty() && !hasHoldPhase)
                JsonData::Fail(actionContext + ".chargeLevels", "requires a phase that ends with Hold.");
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

namespace
{
    LucianCharacterData DecodeCharacter(const Json& document)
    {
        const std::string context = LucianDataLoader::kCharacterPath;
        // 4 で時刻の鍵名を単位つき（Seconds／ClipRatio／PhaseRatio／ActionRatio）にした。
        JsonData::RequireFormatVersion(document, 4, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "movement", "footIK", "skirt", "sword", "drone",
            "actionDefaults", "phaseDefaults", "actions", "lockOn", "justEvade"}, true, context);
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
        JsonData::CheckKeys(drone, {"offset", "followSpeed", "rotationSpeed", "displayDiameter", "orbitDistance2D", "orbitHeight2D", "shooting"}, true, droneContext);
        JsonData::Read(drone, "offset", data.Drone.Offset, droneContext);
        JsonData::Read(drone, "followSpeed", data.Drone.FollowSpeed, droneContext);
        JsonData::Read(drone, "rotationSpeed", data.Drone.RotationSpeed, droneContext);
        JsonData::Read(drone, "displayDiameter", data.Drone.DisplayDiameter, droneContext);
        JsonData::Read(drone, "orbitDistance2D", data.Drone.OrbitDistance2D, droneContext);
        JsonData::Read(drone, "orbitHeight2D", data.Drone.OrbitHeight2D, droneContext);
        if (data.Drone.OrbitDistance2D <= 0.0f) JsonData::Fail(droneContext + ".orbitDistance2D", "must be positive.");
        if (data.Drone.OrbitHeight2D < 0.0f) JsonData::Fail(droneContext + ".orbitHeight2D", "must not be negative.");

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
        if (settings.IntervalSeconds <= 0.0f) JsonData::Fail(shootingContext + ".intervalSeconds", "must be positive.");
        if (settings.ProjectileSpeed <= 0.0f) JsonData::Fail(shootingContext + ".projectileSpeed", "must be positive.");
        if (settings.ProjectileLifetimeSeconds <= 0.0f)
            JsonData::Fail(shootingContext + ".projectileLifetimeSeconds", "must be positive.");
        if (settings.ProjectileRadius <= 0.0f) JsonData::Fail(shootingContext + ".projectileRadius", "must be positive.");
        if (settings.AimRayDistance <= 0.0f) JsonData::Fail(shootingContext + ".aimRayDistance", "must be positive.");
        const auto negative = [](const Vector3& color) { return color.x < 0.0f || color.y < 0.0f || color.z < 0.0f; };
        if (negative(settings.ProjectileDiffuse)) JsonData::Fail(shootingContext + ".projectileDiffuse", "must not be negative.");
        if (negative(settings.ProjectileEmission)) JsonData::Fail(shootingContext + ".projectileEmission", "must not be negative.");
        AttackSettingsLoader::Read(JsonData::Object(shooting, "attack", shootingContext), settings.Attack, true, shootingContext + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Ranged)
            JsonData::Fail(shootingContext + ".attack", "must be valid with type Ranged.");

        const std::string justContext = context + ".justEvade";
        const Json& just = JsonData::Object(document, "justEvade", context);
        JsonData::CheckKeys(just, {"radiusScale", "messageSeconds", "messageFontSize", "messageTopRatio"}, true, justContext);
        JsonData::Read(just, "radiusScale", data.JustEvade.RadiusScale, justContext);
        JsonData::Read(just, "messageSeconds", data.JustEvade.MessageSeconds, justContext);
        JsonData::Read(just, "messageFontSize", data.JustEvade.MessageFontSize, justContext);
        JsonData::Read(just, "messageTopRatio", data.JustEvade.MessageTopRatio, justContext);
        if (data.JustEvade.RadiusScale <= 0.0f) JsonData::Fail(justContext + ".radiusScale", "must be positive.");
        if (data.JustEvade.MessageSeconds < 0.0f) JsonData::Fail(justContext + ".messageSeconds", "must not be negative.");
        if (data.JustEvade.MessageFontSize <= 0.0f) JsonData::Fail(justContext + ".messageFontSize", "must be positive.");
        if (data.JustEvade.MessageTopRatio < 0.0f || data.JustEvade.MessageTopRatio > 1.0f)
            JsonData::Fail(justContext + ".messageTopRatio", "must be between 0 and 1.");

        const std::string lockContext = context + ".lockOn";
        const Json& lockOn = JsonData::Object(document, "lockOn", context);
        JsonData::CheckKeys(lockOn, {"acquireDistance", "releaseDistance", "lockLookSpeed", "unlockLookSpeed"},
            true, lockContext);
        JsonData::Read(lockOn, "acquireDistance", data.LockOn.AcquireDistance, lockContext);
        JsonData::Read(lockOn, "releaseDistance", data.LockOn.ReleaseDistance, lockContext);
        JsonData::Read(lockOn, "lockLookSpeed", data.LockOn.LockLookSpeed, lockContext);
        JsonData::Read(lockOn, "unlockLookSpeed", data.LockOn.UnlockLookSpeed, lockContext);
        if (data.LockOn.AcquireDistance <= 0.0f)
            JsonData::Fail(lockContext + ".acquireDistance", "must be positive.");
        if (data.LockOn.ReleaseDistance < data.LockOn.AcquireDistance)
            JsonData::Fail(lockContext + ".releaseDistance", "must be at least acquireDistance.");
        if (data.LockOn.LockLookSpeed <= 0.0f)
            JsonData::Fail(lockContext + ".lockLookSpeed", "must be positive.");
        if (data.LockOn.UnlockLookSpeed <= 0.0f)
            JsonData::Fail(lockContext + ".unlockLookSpeed", "must be positive.");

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
            if (!animation.IsValid()) JsonData::Fail(entryContext, "contains values outside the allowed ranges.");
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
        result["allowLedgeFall"] = value.AllowLedgeFall;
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
        result["effects"] = OrderedJson::array();
        for (const LucianPhaseEffectSettings& effect : value.Effects)
        {
            OrderedJson entry{{"effect", effect.Effect}};
            if (effect.Seconds) entry["atSeconds"] = JsonData::Number(*effect.Seconds);
            else entry["atPhaseRatio"] = JsonData::Number(effect.Progress);
            entry["offset"] = {JsonData::Number(effect.Offset.x), JsonData::Number(effect.Offset.y), JsonData::Number(effect.Offset.z)};
            result["effects"].push_back(std::move(entry));
        }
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
            if (event.Phase) entry["phase"] = kPhaseNames[static_cast<int>(*event.Phase)];
            if (event.Seconds) entry["atSeconds"] = JsonData::Number(*event.Seconds);
            else entry[event.Phase ? "atPhaseRatio" : "atActionRatio"] = JsonData::Number(event.Progress);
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
            if (window.Phase) entry["phase"] = kPhaseNames[static_cast<int>(*window.Phase)];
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
        result["loop"] = value.Loop;
        result["footIKEnabled"] = value.FootIKEnabled;
        result["footIKSearchDown"] = JsonData::Number(value.FootIKSearchDown);
        result["footIKContactRange"] = JsonData::Number(value.FootIKContactRange);
        result["modelYawOffsetDegrees"] = JsonData::Number(value.ModelYawOffsetDegrees);
        return result;
    }

    // defaults はそのまま残し、各項目には差分だけを保存する。配列は順序と要素数を保つ。
    void RemoveDefaults(OrderedJson& entry, const OrderedJson& defaults)
    {
        for (auto it = entry.begin(); it != entry.end();)
        {
            if (!defaults.contains(it.key())) { ++it; continue; }
            const OrderedJson& defaultValue = defaults.at(it.key());
            if (it.value().is_object() && defaultValue.is_object())
            {
                RemoveDefaults(it.value(), defaultValue);
                if (it.value().empty()) { it = entry.erase(it); continue; }
            }
            else if (it.value() == defaultValue) { it = entry.erase(it); continue; }
            ++it;
        }
    }

    std::filesystem::path ResolveSettingsPath(const char* path)
    {
        std::string resolved, error;
        if (!ResourceManager::ResolvePath(path, resolved, error)) throw std::runtime_error(error);
        return std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
    }
}

bool LucianDataLoader::SaveActions(const LucianActionSettingsSet& actions, std::string& error)
{
    error.clear();
    try
    {
        if (!actions.IsValid()) JsonData::Fail("actions", "invalid action settings.");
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
        if (!decoded.Actions.IsCompatible(animations)) JsonData::Fail("actions", "incompatible with saved animations; save compatible animation settings first.");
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
            if (!(animations.*member).IsValid()) JsonData::Fail(std::string("animations.") + name, "invalid animation settings.");
            OrderedJson entry = WriteAnimation(animations.*member);
            RemoveDefaults(entry, document["defaults"]);
            document["animations"][name] = std::move(entry);
        }
        const LucianAnimationDefinitionSet decoded = DecodeAnimations(document);
        const LucianCharacterData character = DecodeCharacter(JsonData::LoadAsset(kCharacterPath));
        if (!character.Actions.IsCompatible(decoded)) JsonData::Fail("animations", "incompatible with saved actions; save compatible action settings first.");
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
#endif
