#include "Object/Character/AttackWarningSettingsLoader.h"

#include "File/JsonData.h"

#include "Object/Character/AttackWarningSettings.h"

namespace AttackWarningSettingsLoader
{
    void Read(const nlohmann::json& object, AttackWarningSettings& warning, const std::string& context)
    {
        JsonData::CheckKeys(object, {"type", "seconds"}, true, context);
        JsonData::ReadEnum(object, "type", warning.Type,
            {{"justEvade", AttackWarningType::JustEvade}, {"justParry", AttackWarningType::JustParry}}, context);
        JsonData::ReadPositive(object, "seconds", warning.Seconds, context);
    }

    void Write(nlohmann::ordered_json& object, const AttackWarningSettings& warning)
    {
        object["type"] = (warning.Type == AttackWarningType::JustParry) ? "justParry" : "justEvade";
        object["seconds"] = JsonData::Number(warning.Seconds);
    }
}
