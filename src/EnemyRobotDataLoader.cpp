#include "EnemyRobotDataLoader.h"

#include <array>
#include <stdexcept>
#include <utility>
#include "JsonData.h"

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    using ActionMember = EnemyRobotActionSettings EnemyRobotActionSettingsSet::*;
    constexpr std::array<std::pair<const char*, ActionMember>, 7> kActions =
    {{
        {"Idle", &EnemyRobotActionSettingsSet::Idle},
        {"Walk", &EnemyRobotActionSettingsSet::Walk},
        {"WalkBack", &EnemyRobotActionSettingsSet::WalkBack},
        {"Run", &EnemyRobotActionSettingsSet::Run},
        {"Shoot", &EnemyRobotActionSettingsSet::Shoot},
        {"Damaged", &EnemyRobotActionSettingsSet::Damaged},
        {"Dead", &EnemyRobotActionSettingsSet::Dead},
    }};

    using AnimationMember = EnemyRobotAnimationDefinition EnemyRobotAnimationDefinitionSet::*;
    constexpr std::array<std::pair<const char*, AnimationMember>, 7> kAnimations =
    {{
        {"Idle", &EnemyRobotAnimationDefinitionSet::Idle},
        {"Walk", &EnemyRobotAnimationDefinitionSet::Walk},
        {"WalkBack", &EnemyRobotAnimationDefinitionSet::WalkBack},
        {"Run", &EnemyRobotAnimationDefinitionSet::Run},
        {"Shoot", &EnemyRobotAnimationDefinitionSet::Shoot},
        {"Damage", &EnemyRobotAnimationDefinitionSet::Damage},
        {"Death", &EnemyRobotAnimationDefinitionSet::Death},
    }};

    void ReadAction(const Json& object, EnemyRobotActionSettings& action, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"detectionRange", "stopDistance", "maxSpeed", "turnSpeed"}, requireAll, context);
        JsonData::Read(object, "detectionRange", action.DetectionRange, context);
        JsonData::Read(object, "stopDistance", action.StopDistance, context);
        JsonData::Read(object, "maxSpeed", action.MaxSpeed, context);
        JsonData::Read(object, "turnSpeed", action.TurnSpeed, context);
    }

    void ReadAnimation(
        const Json& object,
        EnemyRobotAnimationDefinition& animation,
        bool requireAll,
        const std::string& context)
    {
        JsonData::CheckKeys(object, {"animationFile", "loop", "playbackSpeed", "blendSeconds", "events"}, requireAll,
            context);
        JsonData::Read(object, "animationFile", animation.AnimationFile, context);
        JsonData::Read(object, "loop", animation.Loop, context);
        JsonData::Read(object, "playbackSpeed", animation.PlaybackSpeed, context);
        JsonData::Read(object, "blendSeconds", animation.BlendSeconds, context);
        JsonData::ReadEvents(object, "events", animation.Events, context);
    }
}

bool EnemyRobotDataLoader::LoadCharacter(EnemyRobotData& outData, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kCharacterPath;
        const Json document = JsonData::LoadAsset(kCharacterPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "movement", "body", "actionDefaults", "actions"},
            true, context);
        EnemyRobotData data;
        JsonData::Read(document, "maxHealth", data.MaxHealth, context);
        if (data.MaxHealth <= 0) JsonData::Fail(context + ".maxHealth", "must be positive.");

        const Json& movement = JsonData::Object(document, "movement", context);
        JsonData::CheckKeys(movement, {"gravity"}, true, context + ".movement");
        JsonData::Read(movement, "gravity", data.Movement.Gravity, context + ".movement");

        const std::string bodyContext = context + ".body";
        const Json& body = JsonData::Object(document, "body", context);
        JsonData::CheckKeys(body, {"radius", "height", "hitFlashSeconds", "hitFlashColor"}, true, bodyContext);
        JsonData::Read(body, "radius", data.Body.Radius, bodyContext);
        JsonData::Read(body, "height", data.Body.Height, bodyContext);
        JsonData::Read(body, "hitFlashSeconds", data.Body.HitFlashSeconds, bodyContext);
        JsonData::Read(body, "hitFlashColor", data.Body.HitFlashColor, bodyContext);
        if (data.Body.Radius <= 0.0f || data.Body.Height <= 0.0f || data.Body.HitFlashSeconds < 0.0f)
            JsonData::Fail(bodyContext, "radius and height must be positive and the flash time must not be negative.");
        const DirectX::SimpleMath::Vector3& flashColor = data.Body.HitFlashColor;
        if (flashColor.x < 0.0f || flashColor.y < 0.0f || flashColor.z < 0.0f)
            JsonData::Fail(bodyContext + ".hitFlashColor", "must not be negative.");

        EnemyRobotActionSettings defaults;
        ReadAction(JsonData::Object(document, "actionDefaults", context), defaults, true, context + ".actionDefaults");
        const Json& actions = JsonData::Object(document, "actions", context);
        const std::string actionsContext = context + ".actions";
        JsonData::CheckKeys(actions, {"Idle", "Walk", "WalkBack", "Run", "Shoot", "Damaged", "Dead"}, true,
            actionsContext);
        for (const auto& [name, member] : kActions)
        {
            EnemyRobotActionSettings& action = data.Actions.*member;
            action = defaults;
            ReadAction(JsonData::Object(actions, name, actionsContext), action, false, actionsContext + "." + name);
        }
        outData = std::move(data);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::LoadAnimations(EnemyRobotAnimationDefinitionSet& outAnimations, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kAnimationPath;
        const Json document = JsonData::LoadAsset(kAnimationPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "animations"}, true, context);
        EnemyRobotAnimationDefinition defaults;
        ReadAnimation(JsonData::Object(document, "defaults", context), defaults, true, context + ".defaults");
        const Json& animations = JsonData::Object(document, "animations", context);
        const std::string animationsContext = context + ".animations";
        JsonData::CheckKeys(animations, {"Idle", "Walk", "WalkBack", "Run", "Shoot", "Damage", "Death"}, true,
            animationsContext);
        EnemyRobotAnimationDefinitionSet result;
        for (const auto& [name, member] : kAnimations)
        {
            EnemyRobotAnimationDefinition& animation = result.*member;
            animation = defaults;
            ReadAnimation(JsonData::Object(animations, name, animationsContext), animation, false,
                animationsContext + "." + name);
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
