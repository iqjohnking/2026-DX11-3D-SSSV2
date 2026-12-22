#include "UI/HUD/ActionHintsDataLoader.h"

#include <string>
#include <utility>

#include "File/JsonData.h"

bool ActionHintsDataLoader::Load(ActionHintsDefinition& outDefinition, std::string& error)
{
    const std::string path = kPath;
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "style"}, true, path);
        JsonData::RequireFormatVersion(document, 2, path);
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
