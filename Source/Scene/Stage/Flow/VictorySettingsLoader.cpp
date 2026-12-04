#include "Scene/Stage/Flow/VictorySettingsLoader.h"

#include <algorithm>
#include <utility>

#include "Audio/SoundDefinitionsLoader.h"

#include "File/JsonData.h"

bool VictorySettingsLoader::Load(VictorySettings& outSettings, std::string& error)
{
    const std::string path = "assets/settings/victory.json";
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "sound", "bgmDucking", "animation", "animationBlendSeconds", "animationSpeed", "skippable", "camera"}, true, path);
        JsonData::RequireFormatVersion(document, 1, path);
        VictorySettings settings;
        JsonData::Read(document, "sound", settings.Sound, path);
        JsonData::Read(document, "bgmDucking", settings.BgmDucking, path);
        JsonData::Read(document, "animation", settings.Animation.Name, path);
        JsonData::Read(document, "animationBlendSeconds", settings.Animation.BlendSeconds, path);
        JsonData::Read(document, "animationSpeed", settings.Animation.Speed, path);
        JsonData::Read(document, "skippable", settings.IsSkippable, path);
        if (settings.Animation.Name.empty())
        {
            JsonData::Fail(path + ".animation", "must not be empty.");
        }
        if (settings.Animation.BlendSeconds < 0.0f)
        {
            JsonData::Fail(path + ".animationBlendSeconds", "must not be negative.");
        }
        if (settings.Animation.Speed <= 0.0f)
        {
            JsonData::Fail(path + ".animationSpeed", "must be positive.");
        }
        if (settings.BgmDucking < 0.0f || settings.BgmDucking > 1.0f)
        {
            JsonData::Fail(path + ".bgmDucking", "must be 0 to 1.");
        }
        std::vector<SoundDefinition> sounds;
        if (!SoundDefinitionsLoader::Load(sounds, error)) return false;

        const std::vector<SoundDefinition>::iterator sound = std::find_if(sounds.begin(), sounds.end(), [&](const SoundDefinition& value) { return value.Name == settings.Sound; });
        if (sound == sounds.end() || sound->Settings.IsLooping || sound->Settings.Category != SoundCategory::SE)
        {
            JsonData::Fail(path + ".sound", "must name a non-looping SE in sounds.json.");
        }
        const std::string cameraPath = path + ".camera";
        const nlohmann::json& camera = JsonData::Object(document, "camera", path);
        JsonData::CheckKeys(camera, {"positionOffset", "lookAtOffset", "durationSeconds"}, true, cameraPath);
        JsonData::Read(camera, "positionOffset", settings.Camera.PositionOffset, cameraPath);
        JsonData::Read(camera, "lookAtOffset", settings.Camera.LookAtOffset, cameraPath);
        JsonData::Read(camera, "durationSeconds", settings.Camera.DurationSeconds, cameraPath);
        if (settings.Camera.DurationSeconds <= 0.0f)
        {
            JsonData::Fail(cameraPath + ".durationSeconds", "must be positive.");
        }
        const DirectX::SimpleMath::Vector3 direction = settings.Camera.LookAtOffset - settings.Camera.PositionOffset;
        if (direction.LengthSquared() <= 1.0e-6f || direction.Cross(DirectX::SimpleMath::Vector3::Up).LengthSquared() <= 1.0e-6f)
        {
            JsonData::Fail(cameraPath, "position and look-at offsets must form a valid camera view.");
        }
        outSettings = std::move(settings);
        error.clear();
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
