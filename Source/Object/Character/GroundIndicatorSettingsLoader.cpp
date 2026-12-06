#include "Object/Character/GroundIndicatorSettingsLoader.h"

#include <exception>
#include "File/JsonData.h"

namespace
{
    constexpr const char* kSettingsPath = "assets/settings/ground_indicator.json";
}

// ===== 設定の読み込み =====

// 全 14 項目を読み、欠けた項目・未知の項目・範囲外の値は、ファイル名と項目名付きの錯誤にする。
// 項目ごとに一行ずつ読むため長いが、処理は読み込みと検査だけ。
bool GroundIndicatorSettingsLoader::Load(PlayerGroundIndicatorSettings& outSettings, std::string& error)
{
    try
    {
        const std::string context = kSettingsPath;
        const nlohmann::json document = JsonData::LoadAsset(kSettingsPath);
        JsonData::RequireFormatVersion(document, 2, context);
        JsonData::CheckKeys(document, {"formatVersion", "texture", "diameter", "surfaceOffset", "rotationRadiansPerSecond",
            "searchDepth", "surfaceTolerance", "minimumVisibleHeight", "fadeInSeconds", "fadeOutSeconds", "color",
            "jumpAppearSeconds", "jumpLifetimeSeconds", "jumpStartDiameter", "jumpEndDiameter"}, true, context);
        PlayerGroundIndicatorSettings settings;
        JsonData::Read(document, "texture", settings.TexturePath, context);
        JsonData::Read(document, "diameter", settings.Diameter, context);
        JsonData::Read(document, "surfaceOffset", settings.SurfaceOffset, context);
        JsonData::Read(document, "rotationRadiansPerSecond", settings.RotationRadiansPerSecond, context);
        JsonData::Read(document, "searchDepth", settings.SearchDepth, context);
        JsonData::Read(document, "surfaceTolerance", settings.SurfaceTolerance, context);
        JsonData::Read(document, "minimumVisibleHeight", settings.MinimumVisibleHeight, context);
        JsonData::Read(document, "fadeInSeconds", settings.FadeInSeconds, context);
        JsonData::Read(document, "fadeOutSeconds", settings.FadeOutSeconds, context);
        JsonData::Read(document, "color", settings.Color, context);
        JsonData::Read(document, "jumpAppearSeconds", settings.JumpAppearSeconds, context);
        JsonData::Read(document, "jumpLifetimeSeconds", settings.JumpLifetimeSeconds, context);
        JsonData::Read(document, "jumpStartDiameter", settings.JumpStartDiameter, context);
        JsonData::Read(document, "jumpEndDiameter", settings.JumpEndDiameter, context);
        if (settings.TexturePath.empty())
        {
            JsonData::Fail(context + ".texture", "must not be empty.");
        }
        // 時間は除数に使うため正の値に限る。
        if (settings.Diameter <= 0.0f || settings.SearchDepth <= 0.0f || settings.SurfaceTolerance < 0.0f ||
            settings.FadeInSeconds <= 0.0f || settings.FadeOutSeconds <= 0.0f || settings.JumpAppearSeconds <= 0.0f ||
            settings.JumpLifetimeSeconds <= settings.JumpAppearSeconds || settings.JumpStartDiameter <= 0.0f ||
            settings.JumpEndDiameter <= 0.0f)
        {
            JsonData::Fail(context, "sizes and times must be positive, and the jump lifetime must exceed its appear time.");
        }
        outSettings = settings;
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
