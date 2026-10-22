#include "ActionHintsDataLoader.h"

#include <array>
#include <iterator>
#include <span>
#include <utility>
#include "JsonData.h"
#include "TextRenderer.h"

namespace
{
    const char* const kLabelKeys[] =
    {
        "attackA", "attackB", "attackC", "heavyAttack", "airHeavyAttack",
        "jump", "doubleJump", "dodge", "continueRun"
    };
    static_assert(std::size(kLabelKeys) == static_cast<std::size_t>(ActionHintId::Count));
    // InputSource の Space 以降と同じ並び。
    const char* const kInputNameKeys[] = {"space", "shift", "mouseLeft", "mouseRight", "leftStick", "rightTrigger"};
    static_assert(std::size(kInputNameKeys) == std::tuple_size_v<decltype(ActionHintsDefinition::InputNames)>);

    std::wstring ReadText(const nlohmann::json& object, const char* key, const std::string& context)
    {
        std::string text;
        JsonData::Read(object, key, text, context);
        const std::string path = context + "." + key;
        if (text.empty() || text.find_first_of("\r\n\t") != std::string::npos || text.find('\0') != std::string::npos)
            JsonData::Fail(path, "expected nonempty single-line text.");
        std::wstring result;
        if (FAILED(TextRenderer::ConvertUtf8(text, result))) JsonData::Fail(path, "invalid UTF-8 text.");
        return result;
    }
}

bool ActionHintsDataLoader::Load(ActionHintsDefinition& outDefinition, std::string& error)
{
    const std::string path = kPath;
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "style", "labels", "holdSuffix", "inputNames",
            "bindingPrefix", "bindingSeparator", "bindingSuffix"}, true, path);
        JsonData::RequireFormatVersion(document, 1, path);
        ActionHintsDefinition definition;
        const nlohmann::json& style = JsonData::Object(document, "style", path);
        const std::string stylePath = path + ".style";
        JsonData::CheckKeys(style, {"referenceWidth", "referenceHeight", "width", "right", "top", "fontSize",
            "rowHeight", "rowGap", "shadowOffset", "color", "shadowColor"}, true, stylePath);
        const auto readNumber = [&](const char* key, float& value, bool positive)
        {
            JsonData::Read(style, key, value, stylePath);
            if (positive ? value <= 0.0f : value < 0.0f)
                JsonData::Fail(stylePath + "." + key, positive ? "expected a positive number." : "expected a nonnegative number.");
        };
        readNumber("referenceWidth", definition.ReferenceWidth, true);
        readNumber("referenceHeight", definition.ReferenceHeight, true);
        readNumber("width", definition.Width, true);
        readNumber("right", definition.Right, false);
        readNumber("top", definition.Top, false);
        readNumber("fontSize", definition.FontSize, true);
        readNumber("rowHeight", definition.RowHeight, true);
        readNumber("rowGap", definition.RowGap, false);
        readNumber("shadowOffset", definition.ShadowOffset, false);
        if (definition.Width + definition.Right > definition.ReferenceWidth)
            JsonData::Fail(stylePath + ".width", "width and right must fit referenceWidth.");
        if (definition.RowHeight < definition.FontSize || definition.Top + definition.RowHeight > definition.ReferenceHeight)
            JsonData::Fail(stylePath + ".rowHeight", "must fit the font and referenceHeight.");
        const auto readColor = [&](const char* key, std::array<float, 4>& value)
        {
            DirectX::SimpleMath::Color color;
            JsonData::Read(style, key, color, stylePath);
            value = {color.x, color.y, color.z, color.w};
            for (float component : value)
                if (component < 0.0f || component > 1.0f) JsonData::Fail(stylePath + "." + key, "expected RGBA in [0, 1].");
        };
        readColor("color", definition.Color);
        readColor("shadowColor", definition.ShadowColor);
        const nlohmann::json& labels = JsonData::Object(document, "labels", path);
        JsonData::CheckKeys(labels, std::span<const char* const>(kLabelKeys), true, path + ".labels");
        for (std::size_t i = 0; i < std::size(kLabelKeys); ++i)
            definition.Labels[i] = ReadText(labels, kLabelKeys[i], path + ".labels");
        definition.HoldSuffix = ReadText(document, "holdSuffix", path);
        const nlohmann::json& inputNames = JsonData::Object(document, "inputNames", path);
        JsonData::CheckKeys(inputNames, std::span<const char* const>(kInputNameKeys), true, path + ".inputNames");
        for (std::size_t i = 0; i < std::size(kInputNameKeys); ++i)
            definition.InputNames[i] = ReadText(inputNames, kInputNameKeys[i], path + ".inputNames");
        definition.BindingPrefix = ReadText(document, "bindingPrefix", path);
        definition.BindingSeparator = ReadText(document, "bindingSeparator", path);
        definition.BindingSuffix = ReadText(document, "bindingSuffix", path);
        outDefinition = std::move(definition);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
