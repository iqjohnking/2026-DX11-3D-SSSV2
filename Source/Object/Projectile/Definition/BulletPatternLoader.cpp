#include "Object/Projectile/Definition/BulletPatternLoader.h"

#include <stdexcept>
#include <utility>

#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    void ReadPattern(const Json& object, BulletPatternSettings& pattern, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"count", "spreadDegrees", "waves", "aim", "projectileSpeed",
            "projectileLifetimeSeconds", "projectileRadius", "projectileStyle", "projectileIntensity"}, isAllRequired, context);
        JsonData::Read(object, "count", pattern.Count, context);
        JsonData::Read(object, "spreadDegrees", pattern.SpreadDegrees, context);
        JsonData::Read(object, "waves", pattern.Waves, context);
        JsonData::ReadEnum(object, "aim", pattern.Aim,
            {{"eachWave", BulletPatternAim::EachWave}, {"lockAtStart", BulletPatternAim::LockAtStart}}, context);
        JsonData::Read(object, "projectileSpeed", pattern.ProjectileSpeed, context);
        JsonData::Read(object, "projectileLifetimeSeconds", pattern.ProjectileLifetimeSeconds, context);
        JsonData::Read(object, "projectileRadius", pattern.ProjectileRadius, context);
        JsonData::Read(object, "projectileStyle", pattern.ProjectileStyle, context);
        JsonData::Read(object, "projectileIntensity", pattern.ProjectileIntensity, context);
    }

    void Validate(const BulletPatternSettings& pattern, const std::string& context)
    {
        if (pattern.Count < 1 || pattern.Waves < 1)
        {
            JsonData::Fail(context, "count and waves must be at least 1.");
        }
        if (pattern.SpreadDegrees < 0.0f || pattern.SpreadDegrees > 180.0f)
        {
            JsonData::Fail(context + ".spreadDegrees", "must be 0 to 180.");
        }
        if (pattern.ProjectileSpeed <= 0.0f || pattern.ProjectileLifetimeSeconds <= 0.0f || pattern.ProjectileRadius <= 0.0f)
        {
            JsonData::Fail(context, "projectileSpeed, projectileLifetimeSeconds and projectileRadius must be positive.");
        }
        if (pattern.ProjectileIntensity < 0.0f)
        {
            JsonData::Fail(context + ".projectileIntensity", "must not be negative.");
        }
        if (pattern.ProjectileStyle.empty())
        {
            JsonData::Fail(context + ".projectileStyle", "must not be empty.");
        }
    }
}

bool BulletPatternLoader::Load(const std::string& name, BulletPatternSettings& outPattern, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "patterns"}, true, context);
        BulletPatternSettings pattern;
        ReadPattern(JsonData::Object(document, "defaults", context), pattern, true, context + ".defaults");
        const Json& patterns = JsonData::Object(document, "patterns", context);
        const std::string patternContext = context + ".patterns." + name;
        if (!patterns.contains(name))
        {
            JsonData::Fail(context + ".patterns", "\"" + name + "\" is missing.");
        }
        const Json& entry = patterns.at(name);
        JsonData::RequireObject(entry, patternContext);
        pattern.Name = name;
        ReadPattern(entry, pattern, false, patternContext);
        Validate(pattern, patternContext);
        outPattern = std::move(pattern);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

#if defined(_DEBUG)
bool BulletPatternLoader::LoadAll(std::vector<BulletPatternSettings>& outPatterns, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        // 手書きの並びのまま一覧に出すため、順序を保つ文書で名前を集める。
        const nlohmann::ordered_json document = JsonFile::LoadOrdered(AssetPath::ResolveFilePath(kPath));
        std::vector<BulletPatternSettings> result;
        for (const auto& [name, value] : document.at("patterns").items())
        {
            (void)value;
            BulletPatternSettings pattern;
            if (!Load(name, pattern, error)) return false;

            result.push_back(std::move(pattern));
        }
        outPatterns = std::move(result);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool BulletPatternLoader::SaveAll(const std::vector<BulletPatternSettings>& patterns, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        const nlohmann::ordered_json defaults = document["defaults"];
        for (const BulletPatternSettings& pattern : patterns)
        {
            Validate(pattern, std::string(kPath) + ".patterns." + pattern.Name);
            nlohmann::ordered_json& entry = document["patterns"][pattern.Name];
            JsonData::WriteDiff(entry, defaults, "count", pattern.Count);
            JsonData::WriteDiff(entry, defaults, "spreadDegrees", JsonData::Number(pattern.SpreadDegrees));
            JsonData::WriteDiff(entry, defaults, "waves", pattern.Waves);
            JsonData::WriteDiff(entry, defaults, "aim", (pattern.Aim == BulletPatternAim::EachWave) ? "eachWave" : "lockAtStart");
            JsonData::WriteDiff(entry, defaults, "projectileSpeed", JsonData::Number(pattern.ProjectileSpeed));
            JsonData::WriteDiff(entry, defaults, "projectileLifetimeSeconds", JsonData::Number(pattern.ProjectileLifetimeSeconds));
            JsonData::WriteDiff(entry, defaults, "projectileRadius", JsonData::Number(pattern.ProjectileRadius));
            JsonData::WriteDiff(entry, defaults, "projectileStyle", pattern.ProjectileStyle);
            JsonData::WriteDiff(entry, defaults, "projectileIntensity", JsonData::Number(pattern.ProjectileIntensity));
        }
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif
