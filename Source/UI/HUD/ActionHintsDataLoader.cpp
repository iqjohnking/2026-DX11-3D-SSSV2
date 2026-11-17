#include "UI/HUD/ActionHintsDataLoader.h"

#include <array>
#include <cstddef>
#include <iterator>
#include <span>
#include <string>
#include <utility>

#include "File/JsonData.h"

#include "Graphics/Text/TextRenderer.h"

namespace
{
    const char* const kLabelKeys[] =
    {
        "attackA", "attackB", "attackC", "heavyAttack", "airHeavyAttack", "airAttack",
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
        {
            JsonData::Fail(path, "expected nonempty single-line text.");
        }
        std::wstring result;
        if (FAILED(TextRenderer::ConvertUtf8(text, result)))
        {
            JsonData::Fail(path, "invalid UTF-8 text.");
        }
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
        JsonData::ReadPositive(style, "referenceWidth", definition.ReferenceWidth, stylePath);
        JsonData::ReadPositive(style, "referenceHeight", definition.ReferenceHeight, stylePath);
        JsonData::ReadPositive(style, "width", definition.Width, stylePath);
        JsonData::ReadNonNegative(style, "right", definition.Right, stylePath);
        JsonData::ReadNonNegative(style, "top", definition.Top, stylePath);
        JsonData::ReadPositive(style, "fontSize", definition.FontSize, stylePath);
        JsonData::ReadPositive(style, "rowHeight", definition.RowHeight, stylePath);
        JsonData::ReadNonNegative(style, "rowGap", definition.RowGap, stylePath);
        JsonData::ReadNonNegative(style, "shadowOffset", definition.ShadowOffset, stylePath);
        if (definition.Width + definition.Right > definition.ReferenceWidth)
        {
            JsonData::Fail(stylePath + ".width", "width and right must fit referenceWidth.");
        }
        if (definition.RowHeight < definition.FontSize || definition.Top + definition.RowHeight > definition.ReferenceHeight)
        {
            JsonData::Fail(stylePath + ".rowHeight", "must fit the font and referenceHeight.");
        }
        DirectX::SimpleMath::Color color;
        JsonData::ReadColor01(style, "color", color, stylePath);
        definition.Color = {color.x, color.y, color.z, color.w};
        DirectX::SimpleMath::Color shadowColor;
        JsonData::ReadColor01(style, "shadowColor", shadowColor, stylePath);
        definition.ShadowColor = {shadowColor.x, shadowColor.y, shadowColor.z, shadowColor.w};
        const nlohmann::json& labels = JsonData::Object(document, "labels", path);
        JsonData::CheckKeys(labels, std::span<const char* const>(kLabelKeys), true, path + ".labels");
        for (std::size_t i = 0; i < std::size(kLabelKeys); ++i)
        {
            definition.Labels[i] = ReadText(labels, kLabelKeys[i], path + ".labels");
        }
        definition.HoldSuffix = ReadText(document, "holdSuffix", path);
        const nlohmann::json& inputNames = JsonData::Object(document, "inputNames", path);
        JsonData::CheckKeys(inputNames, std::span<const char* const>(kInputNameKeys), true, path + ".inputNames");
        for (std::size_t i = 0; i < std::size(kInputNameKeys); ++i)
        {
            definition.InputNames[i] = ReadText(inputNames, kInputNameKeys[i], path + ".inputNames");
        }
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
