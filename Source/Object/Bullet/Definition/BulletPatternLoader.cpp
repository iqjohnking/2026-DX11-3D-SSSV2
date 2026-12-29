#include "Object/Bullet/Definition/BulletPatternLoader.h"

#include <iterator>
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
        JsonData::CheckKeys(object, {"count", "shape", "spreadDegrees", "waves", "aim", "intervalMinSeconds", "intervalMaxSeconds", "bulletSpeed",
            "bulletLifetimeSeconds", "bulletRadius", "bulletStyle", "bulletIntensity"}, isAllRequired, context);
        JsonData::Read(object, "count", pattern.Count, context);
        JsonData::ReadEnum(object, "shape", pattern.Shape,
            {{"fan", BulletPatternShape::Fan}, {"cone", BulletPatternShape::Cone}}, context);
        JsonData::Read(object, "spreadDegrees", pattern.SpreadDegrees, context);
        JsonData::Read(object, "waves", pattern.Waves, context);
        JsonData::ReadEnum(object, "aim", pattern.Aim,
            {{"eachWave", BulletPatternAim::EachWave}, {"lockAtStart", BulletPatternAim::LockAtStart}}, context);
        JsonData::Read(object, "intervalMinSeconds", pattern.IntervalMinSeconds, context);
        JsonData::Read(object, "intervalMaxSeconds", pattern.IntervalMaxSeconds, context);
        JsonData::Read(object, "bulletSpeed", pattern.BulletSpeed, context);
        JsonData::Read(object, "bulletLifetimeSeconds", pattern.BulletLifetimeSeconds, context);
        JsonData::Read(object, "bulletRadius", pattern.BulletRadius, context);
        JsonData::Read(object, "bulletStyle", pattern.BulletStyle, context);
        JsonData::Read(object, "bulletIntensity", pattern.BulletIntensity, context);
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
        const bool isTimed = pattern.IntervalMaxSeconds > 0.0f;
        if (pattern.IntervalMinSeconds < 0.0f || pattern.IntervalMaxSeconds < pattern.IntervalMinSeconds ||
            isTimed != (pattern.IntervalMinSeconds > 0.0f))
        {
            JsonData::Fail(context + ".intervalMinSeconds", "intervals must both be 0, or 0 < intervalMinSeconds <= intervalMaxSeconds.");
        }
        if (pattern.BulletSpeed <= 0.0f || pattern.BulletLifetimeSeconds <= 0.0f || pattern.BulletRadius <= 0.0f)
        {
            JsonData::Fail(context, "bulletSpeed, bulletLifetimeSeconds and bulletRadius must be positive.");
        }
        if (pattern.BulletIntensity < 0.0f)
        {
            JsonData::Fail(context + ".bulletIntensity", "must not be negative.");
        }
        if (pattern.BulletStyle.empty())
        {
            JsonData::Fail(context + ".bulletStyle", "must not be empty.");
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
bool BulletPatternLoader::LoadAll(std::map<std::string, BulletPatternSettings>& outPatterns, BulletPatternSettings& outDefaults, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        const Json document = JsonData::LoadAsset(kPath);
        BulletPatternSettings defaults;
        ReadPattern(JsonData::Object(document, "defaults", context), defaults, true, context + ".defaults");
        std::map<std::string, BulletPatternSettings> result;
        for (const auto& [name, value] : JsonData::Object(document, "patterns", context).items())
        {
            (void)value;
            BulletPatternSettings pattern;
            if (!Load(name, pattern, error)) return false;

            result.emplace(name, std::move(pattern));
        }
        outPatterns = std::move(result);
        outDefaults = std::move(defaults);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool BulletPatternLoader::SaveAll(const std::map<std::string, BulletPatternSettings>& patterns, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        const nlohmann::ordered_json defaults = document["defaults"];
        nlohmann::ordered_json& entries = document["patterns"];
        for (auto entry = entries.begin(); entry != entries.end();)
        {
            entry = patterns.contains(entry.key()) ? std::next(entry) : entries.erase(entry);
        }
        for (const auto& [name, pattern] : patterns)
        {
            Validate(pattern, std::string(kPath) + ".patterns." + name);
            // 全項目が defaults と同じでも、空の object として残す。
            nlohmann::ordered_json& entry = *entries.emplace(name, nlohmann::ordered_json::object()).first;
            JsonData::WriteDiff(entry, defaults, "count", pattern.Count);
            JsonData::WriteDiff(entry, defaults, "shape", (pattern.Shape == BulletPatternShape::Fan) ? "fan" : "cone");
            JsonData::WriteDiff(entry, defaults, "spreadDegrees", JsonData::Number(pattern.SpreadDegrees));
            JsonData::WriteDiff(entry, defaults, "waves", pattern.Waves);
            JsonData::WriteDiff(entry, defaults, "aim", (pattern.Aim == BulletPatternAim::EachWave) ? "eachWave" : "lockAtStart");
            JsonData::WriteDiff(entry, defaults, "intervalMinSeconds", JsonData::Number(pattern.IntervalMinSeconds));
            JsonData::WriteDiff(entry, defaults, "intervalMaxSeconds", JsonData::Number(pattern.IntervalMaxSeconds));
            JsonData::WriteDiff(entry, defaults, "bulletSpeed", JsonData::Number(pattern.BulletSpeed));
            JsonData::WriteDiff(entry, defaults, "bulletLifetimeSeconds", JsonData::Number(pattern.BulletLifetimeSeconds));
            JsonData::WriteDiff(entry, defaults, "bulletRadius", JsonData::Number(pattern.BulletRadius));
            JsonData::WriteDiff(entry, defaults, "bulletStyle", pattern.BulletStyle);
            JsonData::WriteDiff(entry, defaults, "bulletIntensity", JsonData::Number(pattern.BulletIntensity));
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
