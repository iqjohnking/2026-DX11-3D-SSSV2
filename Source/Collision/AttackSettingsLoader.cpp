#include "Collision/AttackSettingsLoader.h"

#include "Collision/AttackSettings.h"

#include "File/JsonData.h"

using Json = nlohmann::json;

namespace AttackSettingsLoader
{
    void Read(const Json& object, AttackSettings& attack, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"damage", "type", "strength", "knockbackSpeed", "launchSpeed",
            "knockbackSeconds", "shakeDistance", "shakeSeconds"}, isAllRequired, context);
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
}
