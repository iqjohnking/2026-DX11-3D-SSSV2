/// @file
/// @brief 一時停止メニューの設定を検証し、表示と操作に使う定義へ変換する。

#include "UI/Pause/PauseMenuDefinition.h"

#include <algorithm>
#include <utility>

#include "File/JsonData.h"

namespace
{
    using Json = nlohmann::json;
    struct StyleField
    {
        const char* Key;
        float PauseMenuStyle::* Member;
        bool IsPositiveRequired = false;
    };
    const StyleField kStyleFields[] =
    {
        {"referenceHeight", &PauseMenuStyle::ReferenceHeight, true},
        {"fontSize", &PauseMenuStyle::FontSize, true},
        {"titleLeft", &PauseMenuStyle::TitleLeft},
        {"titleTop", &PauseMenuStyle::TitleTop},
        {"headerBottom", &PauseMenuStyle::HeaderBottom},
        {"footerTop", &PauseMenuStyle::FooterTop},
        {"mainTop", &PauseMenuStyle::MainTop},
        {"mainPitch", &PauseMenuStyle::MainPitch},
        {"mainHeight", &PauseMenuStyle::MainHeight, true},
        {"mainLeft", &PauseMenuStyle::MainLeft},
        {"mainDiagonal", &PauseMenuStyle::MainDiagonal},
        {"mainInset", &PauseMenuStyle::MainInset},
        {"mainWidth", &PauseMenuStyle::MainWidth, true},
        {"optionTop", &PauseMenuStyle::OptionTop},
        {"optionPitch", &PauseMenuStyle::OptionPitch},
        {"controlsPitch", &PauseMenuStyle::ControlsPitch, true},
        {"controlsLeft", &PauseMenuStyle::ControlsLeft},
        {"controlsCellOffset", &PauseMenuStyle::ControlsCellOffset, true},
        {"controlsRibbonLeft", &PauseMenuStyle::ControlsRibbonLeft},
        {"controlsRibbonWidth", &PauseMenuStyle::ControlsRibbonWidth, true},
        {"controlsRibbonSeconds", &PauseMenuStyle::ControlsRibbonSeconds, true},
        {"optionHeight", &PauseMenuStyle::OptionHeight, true},
        {"optionLeft", &PauseMenuStyle::OptionLeft},
        {"optionDiagonal", &PauseMenuStyle::OptionDiagonal},
        {"optionInset", &PauseMenuStyle::OptionInset},
        {"controlOffset", &PauseMenuStyle::ControlOffset},
        {"toggleWidth", &PauseMenuStyle::ToggleWidth, true},
        {"choiceWidth", &PauseMenuStyle::ChoiceWidth, true},
        {"sliderWidth", &PauseMenuStyle::SliderWidth, true},
        {"sliderValueGap", &PauseMenuStyle::SliderValueGap},
        {"sliderValueWidth", &PauseMenuStyle::SliderValueWidth, true},
        {"rowPadding", &PauseMenuStyle::RowPadding},
        {"controlTopInset", &PauseMenuStyle::ControlTopInset},
        {"controlHeight", &PauseMenuStyle::ControlHeight, true},
        {"focusTopInset", &PauseMenuStyle::FocusTopInset},
        {"focusHeightExtra", &PauseMenuStyle::FocusHeightExtra},
        {"bandSlope", &PauseMenuStyle::BandSlope},
        {"tabLeft", &PauseMenuStyle::TabLeft},
        {"tabPitch", &PauseMenuStyle::TabPitch},
        {"tabWidth", &PauseMenuStyle::TabWidth, true},
        {"tabTop", &PauseMenuStyle::TabTop},
        {"tabHeight", &PauseMenuStyle::TabHeight, true},
        {"labelInset", &PauseMenuStyle::LabelInset},
        {"textTopInset", &PauseMenuStyle::TextTopInset},
        {"footerTextTop", &PauseMenuStyle::FooterTextTop},
        {"footerTextHeight", &PauseMenuStyle::FooterTextHeight, true},
        {"titleWidth", &PauseMenuStyle::TitleWidth, true},
        {"titleHeight", &PauseMenuStyle::TitleHeight, true},
        {"ribbonTopLeftX", &PauseMenuStyle::RibbonTopLeftX},
        {"ribbonTopLeftY", &PauseMenuStyle::RibbonTopLeftY},
        {"ribbonTopRightX", &PauseMenuStyle::RibbonTopRightX},
        {"ribbonTopRightY", &PauseMenuStyle::RibbonTopRightY},
        {"ribbonBottomRightX", &PauseMenuStyle::RibbonBottomRightX},
        {"ribbonBottomRightY", &PauseMenuStyle::RibbonBottomRightY},
        {"ribbonBottomLeftX", &PauseMenuStyle::RibbonBottomLeftX},
        {"ribbonBottomLeftY", &PauseMenuStyle::RibbonBottomLeftY},
        {"confirmLeft", &PauseMenuStyle::ConfirmLeft},
        {"confirmTop", &PauseMenuStyle::ConfirmTop},
        {"confirmWidth", &PauseMenuStyle::ConfirmWidth, true},
        {"confirmHeight", &PauseMenuStyle::ConfirmHeight, true},
        {"confirmButtonTop", &PauseMenuStyle::ConfirmButtonTop},
        {"confirmButtonLeft", &PauseMenuStyle::ConfirmButtonLeft},
        {"confirmButtonWidth", &PauseMenuStyle::ConfirmButtonWidth, true},
        {"confirmButtonPitch", &PauseMenuStyle::ConfirmButtonPitch},
        {"confirmButtonHeight", &PauseMenuStyle::ConfirmButtonHeight, true},
        {"confirmTextTop", &PauseMenuStyle::ConfirmTextTop},
        {"confirmTextHeight", &PauseMenuStyle::ConfirmTextHeight, true},
        {"choiceGap", &PauseMenuStyle::ChoiceGap},
        {"choiceTextPadding", &PauseMenuStyle::ChoiceTextPadding, true},
        {"sliderTrackHeight", &PauseMenuStyle::SliderTrackHeight, true},
        {"sliderHandleWidth", &PauseMenuStyle::SliderHandleWidth, true},
        {"mainFocusLeftExtra", &PauseMenuStyle::MainFocusLeftExtra},
        {"mainFocusWidthExtra", &PauseMenuStyle::MainFocusWidthExtra},
        {"confirmFocusLeftExtra", &PauseMenuStyle::ConfirmFocusLeftExtra},
        {"confirmFocusWidthExtra", &PauseMenuStyle::ConfirmFocusWidthExtra},
        {"photoTitleLeft", &PauseMenuStyle::PhotoTitleLeft},
        {"photoTitleTop", &PauseMenuStyle::PhotoTitleTop},
        {"photoTitleWidth", &PauseMenuStyle::PhotoTitleWidth, true},
        {"messageTop", &PauseMenuStyle::MessageTop},
        {"messageHeight", &PauseMenuStyle::MessageHeight, true}
    };
    const std::pair<const char*, DirectX::SimpleMath::Color PauseMenuStyle::*> kColorFields[] =
    {
        {"overlay", &PauseMenuStyle::Overlay},
        {"bars", &PauseMenuStyle::Bars},
        {"unselected", &PauseMenuStyle::Unselected},
        {"selected", &PauseMenuStyle::Selected},
        {"focus", &PauseMenuStyle::Focus},
        {"ribbon", &PauseMenuStyle::Ribbon},
        {"confirmation", &PauseMenuStyle::Confirmation},
        {"text", &PauseMenuStyle::Text},
        {"selectedText", &PauseMenuStyle::SelectedText}
    };
}
bool PauseMenuDataLoader::Load(PauseMenuDefinition& outDefinition, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, 1, context);
        JsonData::CheckKeys(document, {"formatVersion", "bgmDucking", "focusRow", "style", "colors", "options", "photoCamera"}, true, context);
        PauseMenuDefinition next;
        JsonData::Read(document, "bgmDucking", next.BgmDucking, context);
        JsonData::Read(document, "focusRow", next.FocusRow, context);
        if (next.BgmDucking < 0.0f || next.BgmDucking > 1.0f)
        {
            JsonData::Fail(context + ".bgmDucking", "must be 0 to 1.");
        }
        if (next.FocusRow < 0)
        {
            JsonData::Fail(context + ".focusRow", "must not be negative.");
        }
        const Json& style = JsonData::Object(document, "style", context);
        std::vector<const char*> keys;
        // 座標やオフセットは画面外も許可する。正の値が必要なのは寸法などだけ。
        for (const StyleField& field : kStyleFields)
        {
            keys.push_back(field.Key);
            JsonData::Read(style, field.Key, next.Style.*field.Member, context + ".style");
            if (field.IsPositiveRequired && next.Style.*field.Member <= 0.0f)
            {
                JsonData::Fail(context + ".style." + field.Key, "must be positive.");
            }
        }
        JsonData::CheckKeys(style, std::span<const char* const>(keys), true, context + ".style");
        if (next.Style.HeaderBottom >= next.Style.OptionTop || next.Style.FooterTop <= next.Style.OptionTop || next.Style.FooterTop >= 1.0f)
        {
            JsonData::Fail(context + ".style.footerTop", "header, rows and footer must not overlap.");
        }
        keys.clear();
        const Json& colors = JsonData::Object(document, "colors", context);
        for (const auto& [key, member] : kColorFields)
        {
            keys.push_back(key);
            DirectX::SimpleMath::Color& color = next.Style.*member;
            JsonData::Read(colors, key, color, context + ".colors");
            if (std::min({color.x, color.y, color.z, color.w}) < 0.0f || std::max({color.x, color.y, color.z, color.w}) > 1.0f)
            {
                JsonData::Fail(context + ".colors." + key, "components must be 0 to 1.");
            }
        }
        JsonData::CheckKeys(colors, std::span<const char* const>(keys), true, context + ".colors");
        keys.clear();
        const Json& options = JsonData::Object(document, "options", context);
        for (const PreferenceBinding& binding : PlayerPreferences::GetBindings())
        {
            keys.push_back(binding.Key);
            const std::string optionContext = context + ".options." + binding.Key;
            const Json& value = JsonData::Object(options, binding.Key, context + ".options");
            PreferenceOption option;
            option.Binding = &binding;
            if (binding.Slider)
            {
                JsonData::CheckKeys(value, {"minimum", "maximum", "step"}, true, optionContext);
                JsonData::Read(value, "minimum", option.Minimum, optionContext);
                JsonData::Read(value, "maximum", option.Maximum, optionContext);
                JsonData::Read(value, "step", option.Step, optionContext);
                if (option.Minimum < 0.0f || option.Minimum >= option.Maximum || option.Step <= 0.0f)
                {
                    JsonData::Fail(optionContext, "range and step are invalid.");
                }
            }
            else
            {
                JsonData::CheckKeys(value, {}, true, optionContext);
                option.Maximum = binding.Toggle ? 1.0f : static_cast<float>(binding.Choices.size() - 1);
                option.Step = 1.0f;
            }
            next.Options.push_back(option);
        }
        JsonData::CheckKeys(options, std::span<const char* const>(keys), true, context + ".options");
        const Json& photo = JsonData::Object(document, "photoCamera", context);
        JsonData::CheckKeys(photo, {"moveSpeed", "verticalSpeed", "mouseRadiansPerPixel", "gamepadRadiansPerSecond", "minPitchDegrees", "maxPitchDegrees"}, true, context + ".photoCamera");
        JsonData::Read(photo, "moveSpeed", next.PhotoCamera.MoveSpeed, context + ".photoCamera");
        JsonData::Read(photo, "verticalSpeed", next.PhotoCamera.VerticalSpeed, context + ".photoCamera");
        JsonData::Read(photo, "mouseRadiansPerPixel", next.PhotoCamera.MouseRadiansPerPixel, context + ".photoCamera");
        JsonData::Read(photo, "gamepadRadiansPerSecond", next.PhotoCamera.GamepadRadiansPerSecond, context + ".photoCamera");
        JsonData::Read(photo, "minPitchDegrees", next.PhotoCamera.MinPitchDegrees, context + ".photoCamera");
        JsonData::Read(photo, "maxPitchDegrees", next.PhotoCamera.MaxPitchDegrees, context + ".photoCamera");
        FreeCameraController validator;
        if (!validator.SetSettings(next.PhotoCamera))
        {
            JsonData::Fail(context + ".photoCamera", "settings are invalid.");
        }
        std::string validation;
        if (!PlayerPreferences::Validate(PlayerPreferencesData{}, next.Options, validation))
        {
            JsonData::Fail(context + ".options", validation);
        }
        outDefinition = std::move(next);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
