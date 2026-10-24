#include "JsonData.h"
#include "Collider.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <utility>
#include "JsonFile.h"
#include "ResourceManager.h"

using Json = nlohmann::json;

namespace
{
    std::string KeyPath(const std::string& context, const char* key)
    {
        return context + "." + key;
    }

    float ToFloat(const Json& value, const std::string& path)
    {
        if (!value.is_number()) JsonData::Fail(path, "expected a number.");
        const double number = value.get<double>();
        const auto result = static_cast<float>(number);
        if (!std::isfinite(number) || !std::isfinite(result)) JsonData::Fail(path, "expected a finite number.");
        return result;
    }
}

void JsonData::Fail(const std::string& context, const std::string& message)
{
    throw std::runtime_error(context + ": " + message);
}

double JsonData::Number(float value)
{
    char buffer[64]{};
    const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc{}) return static_cast<double>(value);
    return std::strtod(buffer, nullptr);
}

Json JsonData::LoadAsset(const std::string& assetPath)
{
    std::string resolved, error;
    if (!ResourceManager::ResolvePath(assetPath, resolved, error)) Fail(assetPath, error);
    const std::filesystem::path path(std::u8string(resolved.begin(), resolved.end()));
    if (!std::filesystem::exists(path)) Fail(assetPath, "file not found.");
    try
    {
        return JsonFile::Load(path);
    }
    catch (const std::exception& exception)
    {
        Fail(assetPath, exception.what());
    }
}

void JsonData::RequireFormatVersion(const Json& document, int version, const std::string& context)
{
    RequireObject(document, context);
    int actual = 0;
    if (!document.contains("formatVersion")) Fail(context, "formatVersion is missing.");
    Read(document, "formatVersion", actual, context);
    if (actual != version) Fail(KeyPath(context, "formatVersion"), "unsupported version " + std::to_string(actual) + ".");
}

void JsonData::RequireObject(const Json& value, const std::string& context)
{
    if (!value.is_object()) Fail(context, "expected an object.");
}

const Json& JsonData::Object(const Json& parent, const char* key, const std::string& context)
{
    if (!parent.contains(key)) Fail(context, std::string("\"") + key + "\" is missing.");
    const Json& value = parent.at(key);
    RequireObject(value, KeyPath(context, key));
    return value;
}

void JsonData::CheckKeys(
    const Json& object,
    std::initializer_list<const char*> keys,
    bool requireAll,
    const std::string& context)
{
    CheckKeys(object, std::span<const char* const>(keys.begin(), keys.size()), requireAll, context);
}

void JsonData::CheckKeys(
    const Json& object,
    std::span<const char* const> keys,
    bool requireAll,
    const std::string& context)
{
    RequireObject(object, context);
    for (const auto& [name, value] : object.items())
    {
        (void)value;
        bool known = false;
        for (const char* key : keys) known = known || name == key;
        if (!known) Fail(context, "unknown key \"" + name + "\".");
    }
    if (!requireAll) return;
    for (const char* key : keys)
        if (!object.contains(key)) Fail(context, std::string("\"") + key + "\" is missing.");
}

void JsonData::Read(const Json& object, const char* key, float& value, const std::string& context)
{
    if (object.contains(key)) value = ToFloat(object.at(key), KeyPath(context, key));
}

void JsonData::Read(const Json& object, const char* key, double& value, const std::string& context)
{
    if (!object.contains(key)) return;
    const Json& entry = object.at(key);
    if (!entry.is_number() || !std::isfinite(entry.get<double>())) Fail(KeyPath(context, key), "expected a finite number.");
    value = entry.get<double>();
}

void JsonData::Read(const Json& object, const char* key, int& value, const std::string& context)
{
    if (!object.contains(key)) return;
    const Json& entry = object.at(key);
    if (!entry.is_number_integer()) Fail(KeyPath(context, key), "expected an integer.");
    const auto number = entry.get<long long>();
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
        Fail(KeyPath(context, key), "integer is out of range.");
    value = static_cast<int>(number);
}

void JsonData::Read(const Json& object, const char* key, bool& value, const std::string& context)
{
    if (!object.contains(key)) return;
    const Json& entry = object.at(key);
    if (!entry.is_boolean()) Fail(KeyPath(context, key), "expected true or false.");
    value = entry.get<bool>();
}

void JsonData::Read(const Json& object, const char* key, std::string& value, const std::string& context)
{
    if (!object.contains(key)) return;
    const Json& entry = object.at(key);
    if (!entry.is_string()) Fail(KeyPath(context, key), "expected a string.");
    value = entry.get<std::string>();
}

void JsonData::Read(
    const Json& object,
    const char* key,
    DirectX::SimpleMath::Vector3& value,
    const std::string& context)
{
    if (!object.contains(key)) return;
    const Json& entry = object.at(key);
    const std::string path = KeyPath(context, key);
    if (!entry.is_array() || entry.size() != 3) Fail(path, "expected three numbers.");
    value = {ToFloat(entry[0], path), ToFloat(entry[1], path), ToFloat(entry[2], path)};
}

void JsonData::ReadEvents(
    const Json& object,
    const char* key,
    std::vector<AnimationEventMarker>& events,
    const std::string& context)
{
    if (!object.contains(key)) return;
    const Json& entries = object.at(key);
    const std::string path = KeyPath(context, key);
    if (!entries.is_array()) Fail(path, "expected an array.");
    std::vector<AnimationEventMarker> result;
    for (std::size_t index = 0; index < entries.size(); ++index)
    {
        const std::string entryPath = path + "[" + std::to_string(index) + "]";
        const Json& entry = entries[index];
        CheckKeys(entry, {"normalizedTime", "name"}, true, entryPath);
        AnimationEventMarker marker;
        Read(entry, "normalizedTime", marker.NormalizedTime, entryPath);
        Read(entry, "name", marker.Name, entryPath);
        if (marker.NormalizedTime < 0.0 || marker.NormalizedTime > 1.0 || marker.Name.empty())
            Fail(entryPath, "time must be 0 to 1 and the name must not be empty.");
        result.push_back(std::move(marker));
    }
    events = std::move(result);
}

void JsonData::Read(
    const Json& object,
    const char* key,
    DirectX::SimpleMath::Color& value,
    const std::string& context)
{
    if (!object.contains(key)) return;
    const Json& entry = object.at(key);
    const std::string path = KeyPath(context, key);
    if (!entry.is_array() || entry.size() != 4) Fail(path, "expected four numbers.");
    value = {ToFloat(entry[0], path), ToFloat(entry[1], path), ToFloat(entry[2], path), ToFloat(entry[3], path)};
}

namespace JsonData
{
    void ReadAttack(const Json& object, AttackSettings& attack, bool requireAll, const std::string& context)
    {
        JsonData::CheckKeys(object, {"damage", "type", "strength", "knockbackSpeed", "launchSpeed",
            "knockbackSeconds", "shakeDistance", "shakeSeconds"}, requireAll, context);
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
