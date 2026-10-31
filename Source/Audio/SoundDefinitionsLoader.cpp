#include "Audio/SoundDefinitionsLoader.h"

#include <utility>

#include "File/JsonData.h"

bool SoundDefinitionsLoader::Load(std::vector<SoundDefinition>& outDefinitions, std::string& error)
{
    const std::string path = "assets/settings/sounds.json";
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "sounds"}, true, path);
        JsonData::RequireFormatVersion(document, 1, path);
        const nlohmann::json& sounds = JsonData::Object(document, "sounds", path);
        if (sounds.empty())
        {
            JsonData::Fail(path + ".sounds", "must not be empty.");
        }
        std::vector<SoundDefinition> definitions;
        for (const auto& [name, entry] : sounds.items())
        {
            const std::string context = path + ".sounds." + name;
            JsonData::CheckKeys(entry, {"files", "category", "loop", "volume", "minSpeed", "maxSpeed"}, true, context);
            SoundDefinition definition;
            definition.Name = name;
            if (name.empty())
            {
                JsonData::Fail(context, "name must not be empty.");
            }
            const nlohmann::json& files = entry.at("files");
            if (!files.is_array() || files.empty())
            {
                JsonData::Fail(context + ".files", "expected a nonempty array.");
            }
            for (const nlohmann::json& file : files)
            {
                if (!file.is_string() || file.get_ref<const std::string&>().empty())
                {
                    JsonData::Fail(context + ".files", "expected nonempty paths.");
                }
                definition.Files.push_back(file.get<std::string>());
            }
            JsonData::ReadEnum(entry, "category", definition.Settings.Category,
                {{"BGM", SoundCategory::BGM}, {"SE", SoundCategory::SE}}, context);
            JsonData::Read(entry, "loop", definition.Settings.IsLooping, context);
            JsonData::Read(entry, "volume", definition.Settings.Volume, context);
            JsonData::Read(entry, "minSpeed", definition.Settings.MinSpeed, context);
            JsonData::Read(entry, "maxSpeed", definition.Settings.MaxSpeed, context);
            if (definition.Settings.Volume < 0.0f || definition.Settings.Volume > XAUDIO2_MAX_VOLUME_LEVEL)
            {
                JsonData::Fail(context + ".volume", "outside the XAudio2 volume range.");
            }
            if (definition.Settings.MinSpeed < XAUDIO2_MIN_FREQ_RATIO ||
                definition.Settings.MaxSpeed > XAUDIO2_MAX_FREQ_RATIO ||
                definition.Settings.MinSpeed > definition.Settings.MaxSpeed)
            {
                JsonData::Fail(context + ".minSpeed/maxSpeed", "outside the XAudio2 speed range or reversed.");
            }
            definitions.push_back(std::move(definition));
        }
        outDefinitions = std::move(definitions);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
