#include "Scene/SceneFlow/SceneFlowLoader.h"

#include <utility>

#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

bool SceneFlowLoader::Load(SceneFlowData& outData, std::string& error)
{
    const std::string path = kPath;
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "titleTexture", "resultTexture", "backgroundMusic", "transition", "cutsceneSkip", "loading"}, true, path);
        JsonData::RequireFormatVersion(document, 1, path);
        SceneFlowData data;
        JsonData::Read(document, "titleTexture", data.TitleTexture, path);
        JsonData::Read(document, "resultTexture", data.ResultTexture, path);
        JsonData::Read(document, "backgroundMusic", data.BackgroundMusic, path);
        for (const char* key : {"titleTexture", "resultTexture", "backgroundMusic"})
        {
            if (document.at(key).get_ref<const std::string&>().empty())
            {
                JsonData::Fail(path + "." + key, "must not be empty.");
            }
        }
        const std::string transitionPath = path + ".transition";
        const nlohmann::json& transition = JsonData::Object(document, "transition", path);
        JsonData::CheckKeys(transition, {"fadeOutSeconds", "fadeInSeconds"}, true, transitionPath);
        JsonData::ReadPositive(transition, "fadeOutSeconds", data.Transition.FadeOutSeconds, transitionPath);
        JsonData::ReadPositive(transition, "fadeInSeconds", data.Transition.FadeInSeconds, transitionPath);

        const std::string skipPath = path + ".cutsceneSkip";
        const nlohmann::json& skip = JsonData::Object(document, "cutsceneSkip", path);
        JsonData::CheckKeys(skip, {"holdSeconds", "fadeOutSeconds", "blackSeconds", "fadeInSeconds"}, true, skipPath);
        JsonData::ReadPositive(skip, "holdSeconds", data.CutsceneSkip.HoldSeconds, skipPath);
        JsonData::ReadPositive(skip, "fadeOutSeconds", data.CutsceneSkip.FadeOutSeconds, skipPath);
        JsonData::ReadNonNegative(skip, "blackSeconds", data.CutsceneSkip.BlackSeconds, skipPath);
        JsonData::ReadPositive(skip, "fadeInSeconds", data.CutsceneSkip.FadeInSeconds, skipPath);

        const std::string context = path + ".loading";
        const nlohmann::json& loading = JsonData::Object(document, "loading", path);
        JsonData::CheckKeys(loading, {"texture", "columns", "rows", "frameCount", "frameWidth", "frameHeight", "paddingPixels", "framesPerSecond", "displaySize", "errorFontSize", "errorTopRatio", "errorText"}, true, context);
        JsonData::Read(loading, "texture", data.LoadingTexture, context);
        JsonData::Read(loading, "columns", data.Columns, context);
        JsonData::Read(loading, "rows", data.Rows, context);
        JsonData::Read(loading, "frameCount", data.FrameCount, context);
        JsonData::Read(loading, "frameWidth", data.FrameWidth, context);
        JsonData::Read(loading, "frameHeight", data.FrameHeight, context);
        JsonData::Read(loading, "paddingPixels", data.PaddingPixels, context);
        JsonData::Read(loading, "framesPerSecond", data.FramesPerSecond, context);
        JsonData::Read(loading, "displaySize", data.DisplaySize, context);
        JsonData::Read(loading, "errorFontSize", data.ErrorFontSize, context);
        JsonData::Read(loading, "errorTopRatio", data.ErrorTopRatio, context);
        JsonData::Read(loading, "errorText", data.ErrorText, context);
        if (data.LoadingTexture.empty())
        {
            JsonData::Fail(context + ".texture", "must not be empty.");
        }
        if (data.Columns <= 0)
        {
            JsonData::Fail(context + ".columns", "must be positive.");
        }
        if (data.Rows <= 0)
        {
            JsonData::Fail(context + ".rows", "must be positive.");
        }
        if (data.FrameCount <= 0 || data.FrameCount > static_cast<long long>(data.Columns) * data.Rows)
        {
            JsonData::Fail(context + ".frameCount", "must fit the sprite sheet.");
        }
        if (data.FrameWidth <= 0)
        {
            JsonData::Fail(context + ".frameWidth", "must be positive.");
        }
        if (data.FrameHeight <= 0)
        {
            JsonData::Fail(context + ".frameHeight", "must be positive.");
        }
        if (data.PaddingPixels < 0)
        {
            JsonData::Fail(context + ".paddingPixels", "must not be negative.");
        }
        if (data.FramesPerSecond <= 0.0f)
        {
            JsonData::Fail(context + ".framesPerSecond", "must be positive.");
        }
        if (data.DisplaySize <= 0.0f)
        {
            JsonData::Fail(context + ".displaySize", "must be positive.");
        }
        if (data.ErrorFontSize <= 0.0f)
        {
            JsonData::Fail(context + ".errorFontSize", "must be positive.");
        }
        if (data.ErrorTopRatio < 0.0f || data.ErrorTopRatio > 1.0f)
        {
            JsonData::Fail(context + ".errorTopRatio", "must be between 0 and 1.");
        }
        if (data.ErrorText.empty())
        {
            JsonData::Fail(context + ".errorText", "must not be empty.");
        }
        outData = std::move(data);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

#if defined(_DEBUG)
bool SceneFlowLoader::SaveTransition(const SceneTransitionSettings& settings, std::string& message)
{
    const std::string context = std::string(kPath) + ".transition";
    if (!(settings.FadeOutSeconds > 0.0f) || !(settings.FadeInSeconds > 0.0f))
    {
        message = context + ": fadeOutSeconds and fadeInSeconds must be positive.";
        return false;
    }
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        nlohmann::ordered_json& transition = document["transition"];
        transition["fadeOutSeconds"] = JsonData::Number(settings.FadeOutSeconds);
        transition["fadeInSeconds"] = JsonData::Number(settings.FadeInSeconds);
        JsonFile::Save(path, document);
        message = std::string("Saved ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}
#endif
