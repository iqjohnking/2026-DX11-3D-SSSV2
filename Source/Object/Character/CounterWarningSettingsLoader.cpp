#include "Object/Character/CounterWarningSettingsLoader.h"

#include "File/JsonData.h"

#include "Object/Character/CounterWarningSettings.h"

namespace CounterWarningSettingsLoader
{
    void Read(const nlohmann::json& object, CounterWarningSettings& warning, const std::string& context)
    {
        JsonData::CheckKeys(object, {"type", "seconds"}, true, context);
        JsonData::ReadEnum(object, "type", warning.Type,
            {{"justEvade", CounterWarningType::JustEvade}, {"justParry", CounterWarningType::JustParry}}, context);
        JsonData::ReadPositive(object, "seconds", warning.Seconds, context);
    }

    void Write(nlohmann::ordered_json& object, const CounterWarningSettings& warning)
    {
        object["type"] = (warning.Type == CounterWarningType::JustParry) ? "justParry" : "justEvade";
        object["seconds"] = JsonData::Number(warning.Seconds);
    }
}
