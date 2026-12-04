#include "File/JsonData.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "File/AssetPath.h"
#include "File/JsonFile.h"

using Json = nlohmann::json;

namespace
{
    constexpr std::string_view kErrorHeading = "JSON 設定ファイルに問題があります。\n";

    std::string KeyPath(const std::string& context, const char* key)
    {
        return context + "." + key;
    }

    float ToFloat(const Json& value, const std::string& path)
    {
        if (!value.is_number())
        {
            JsonData::Fail(path, "expected a number.");
        }
        const double number = value.get<double>();
        const float result = static_cast<float>(number);
        if (!std::isfinite(number) || !std::isfinite(result))
        {
            JsonData::Fail(path, "expected a finite number.");
        }
        return result;
    }
}

std::string JsonData::DescribeError(const std::string& context, std::string_view detail)
{
    if (detail.starts_with(kErrorHeading))
    {
        detail.remove_prefix(kErrorHeading.size());
    }
    return std::string(kErrorHeading) + context + ": " + std::string(detail);
}

void JsonData::Fail(const std::string& context, const std::string& message)
{
    throw std::runtime_error(DescribeError(context, message));
}

double JsonData::Number(float value)
{
    char buffer[64]{};
    const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc{})
    {
        return static_cast<double>(value);
    }
    return std::strtod(buffer, nullptr);
}

nlohmann::ordered_json JsonData::Numbers(const DirectX::SimpleMath::Vector3& value)
{
    return nlohmann::ordered_json::array({Number(value.x), Number(value.y), Number(value.z)});
}

nlohmann::ordered_json JsonData::Numbers(const DirectX::SimpleMath::Color& value)
{
    return nlohmann::ordered_json::array({Number(value.x), Number(value.y), Number(value.z), Number(value.w)});
}

void JsonData::WriteDiff(nlohmann::ordered_json& entry, const nlohmann::ordered_json& defaults, const char* key, const nlohmann::ordered_json& value)
{
    if (defaults.contains(key) && defaults.at(key) == value)
    {
        entry.erase(key);
    }
    else
    {
        entry[key] = value;
    }
}

void JsonData::RemoveDefaults(nlohmann::ordered_json& entry, const nlohmann::ordered_json& defaults)
{
    for (nlohmann::ordered_json::iterator it = entry.begin(); it != entry.end();)
    {
        if (!defaults.contains(it.key()))
        {
            ++it;
            continue;
        }
        const nlohmann::ordered_json& defaultValue = defaults.at(it.key());
        if (it.value().is_object() && defaultValue.is_object())
        {
            RemoveDefaults(it.value(), defaultValue);
            if (it.value().empty())
            {
                it = entry.erase(it);
                continue;
            }
        }
        else if (it.value() == defaultValue)
        {
            it = entry.erase(it);
            continue;
        }
        ++it;
    }
}

Json JsonData::LoadAsset(const std::string& assetPath)
{
    std::string resolved, error;
    if (!AssetPath::Resolve(assetPath, resolved, error))
    {
        Fail(assetPath, error);
    }
    const std::filesystem::path path(std::u8string(resolved.begin(), resolved.end()));
    if (!std::filesystem::exists(path))
    {
        Fail(assetPath, "file not found.");
    }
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
    if (!document.contains("formatVersion"))
    {
        Fail(context, "formatVersion is missing.");
    }
    Read(document, "formatVersion", actual, context);
    if (actual != version)
    {
        Fail(KeyPath(context, "formatVersion"), "unsupported version " + std::to_string(actual) + ".");
    }
}

void JsonData::RequireObject(const Json& value, const std::string& context)
{
    if (!value.is_object())
    {
        Fail(context, "expected an object.");
    }
}

const Json& JsonData::Object(const Json& parent, const char* key, const std::string& context)
{
    if (!parent.contains(key))
    {
        Fail(context, std::string("\"") + key + "\" is missing.");
    }
    const Json& value = parent.at(key);
    RequireObject(value, KeyPath(context, key));
    return value;
}

void JsonData::CheckKeys(
    const Json& object,
    std::initializer_list<const char*> keys,
    bool isAllRequired,
    const std::string& context)
{
    CheckKeys(object, std::span<const char* const>(keys.begin(), keys.size()), isAllRequired, context);
}

void JsonData::CheckKeys(
    const Json& object,
    std::span<const char* const> keys,
    bool isAllRequired,
    const std::string& context)
{
    RequireObject(object, context);
    for (const auto& [name, value] : object.items())
    {
        (void)value;
        bool isKnown = false;
        for (const char* key : keys)
        {
            isKnown = isKnown || name == key;
        }
        if (!isKnown)
        {
            Fail(context, "unknown key \"" + name + "\".");
        }
    }
    if (!isAllRequired) return;

    for (const char* key : keys)
    {
        if (!object.contains(key))
        {
            Fail(context, std::string("\"") + key + "\" is missing.");
        }
    }
}

void JsonData::Read(const Json& object, const char* key, float& value, const std::string& context)
{
    if (object.contains(key))
    {
        value = ToFloat(object.at(key), KeyPath(context, key));
    }
}

void JsonData::ReadPositive(const Json& object, const char* key, float& value, const std::string& context)
{
    Read(object, key, value, context);
    if (value <= 0.0f)
    {
        Fail(KeyPath(context, key), "expected a positive number.");
    }
}

void JsonData::ReadNonNegative(const Json& object, const char* key, float& value, const std::string& context)
{
    Read(object, key, value, context);
    if (value < 0.0f)
    {
        Fail(KeyPath(context, key), "expected a nonnegative number.");
    }
}

void JsonData::ReadColor01(const Json& object, const char* key, DirectX::SimpleMath::Color& value, const std::string& context)
{
    Read(object, key, value, context);
    for (float component : {value.x, value.y, value.z, value.w})
    {
        if (component < 0.0f || component > 1.0f)
        {
            Fail(KeyPath(context, key), "expected RGBA in [0, 1].");
        }
    }
}

bool JsonData::HasNegativeComponent(const DirectX::SimpleMath::Vector3& color)
{
    return color.x < 0.0f || color.y < 0.0f || color.z < 0.0f;
}

void JsonData::Read(const Json& object, const char* key, double& value, const std::string& context)
{
    if (!object.contains(key)) return;

    const Json& entry = object.at(key);
    if (!entry.is_number() || !std::isfinite(entry.get<double>()))
    {
        Fail(KeyPath(context, key), "expected a finite number.");
    }
    value = entry.get<double>();
}

void JsonData::Read(const Json& object, const char* key, int& value, const std::string& context)
{
    if (!object.contains(key)) return;

    const Json& entry = object.at(key);
    if (!entry.is_number_integer())
    {
        Fail(KeyPath(context, key), "expected an integer.");
    }
    const long long number = entry.get<long long>();
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
    {
        Fail(KeyPath(context, key), "integer is out of range.");
    }
    value = static_cast<int>(number);
}

void JsonData::Read(const Json& object, const char* key, bool& isValue, const std::string& context)
{
    if (!object.contains(key)) return;

    const Json& entry = object.at(key);
    if (!entry.is_boolean())
    {
        Fail(KeyPath(context, key), "expected true or false.");
    }
    isValue = entry.get<bool>();
}

void JsonData::Read(const Json& object, const char* key, std::string& value, const std::string& context)
{
    if (!object.contains(key)) return;

    const Json& entry = object.at(key);
    if (!entry.is_string())
    {
        Fail(KeyPath(context, key), "expected a string.");
    }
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
    if (!entry.is_array() || entry.size() != 3)
    {
        Fail(path, "expected three numbers.");
    }
    value = {ToFloat(entry[0], path), ToFloat(entry[1], path), ToFloat(entry[2], path)};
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
    if (!entry.is_array() || entry.size() != 4)
    {
        Fail(path, "expected four numbers.");
    }
    value = {ToFloat(entry[0], path), ToFloat(entry[1], path), ToFloat(entry[2], path), ToFloat(entry[3], path)};
}
