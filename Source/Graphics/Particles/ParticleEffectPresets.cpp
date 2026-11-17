#include "Graphics/Particles/ParticleEffectPresets.h"

#include <climits>
#include <map>
#include <stdexcept>
#include <utility>

#include "File/JsonData.h"

#include "Resource/ResourceManager.h"

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 3;

    template <typename T>
    void ReadRange(const Json& object, const char* key, T& minValue, T& maxValue, const std::string& context)
    {
        if (!object.contains(key)) return;

        const Json& value = object.at(key);
        Json range;
        if (value.is_array())
        {
            if (value.size() != 2)
            {
                JsonData::Fail(context + "." + key, "expected a number or an array of two numbers.");
            }
            range = {{"min", value[0]}, {"max", value[1]}};
        }
        else
        {
            range = {{"min", value}, {"max", value}};
        }
        const std::string rangeContext = context + "." + key;
        JsonData::Read(range, "min", minValue, rangeContext);
        JsonData::Read(range, "max", maxValue, rangeContext);
        if (minValue > maxValue)
        {
            JsonData::Fail(rangeContext, "minimum must not exceed maximum.");
        }
    }

    // ParticleManager::CreateEmitter が補正していた条件を、読み込み時の誤りとして扱う。
    // 0 の spawnInterval は手動発射だけを表す有効な値。
    void ValidateLayer(const ParticleEffectLayerData& layer, const std::string& context)
    {
        const ParticleEmitterSettings& settings = layer.Settings;
        if (layer.TexturePaths.empty())
        {
            JsonData::Fail(context + ".textures", "must not be empty.");
        }
        if (settings.AtlasColumns < 1)
        {
            JsonData::Fail(context + ".atlasColumns", "must be at least 1.");
        }
        if (settings.AtlasRows < 1)
        {
            JsonData::Fail(context + ".atlasRows", "must be at least 1.");
        }
        const long long atlasFrames = static_cast<long long>(settings.AtlasColumns) * settings.AtlasRows;
        if (atlasFrames > INT_MAX)
        {
            JsonData::Fail(context + ".atlasRows", "atlasColumns x atlasRows is too large.");
        }
        if (settings.AtlasFrameStart < 0 || settings.AtlasFrameStart >= atlasFrames)
        {
            JsonData::Fail(context + ".atlasFrameStart", "must be 0 to " + std::to_string(atlasFrames - 1) +
                " (atlasColumns x atlasRows - 1).");
        }
        if (settings.AtlasPaddingPixels < 0)
        {
            JsonData::Fail(context + ".atlasPaddingPixels", "must not be negative.");
        }
        const long long availableFrames = atlasFrames - settings.AtlasFrameStart;
        if (settings.FrameCount < 1 || settings.FrameCount > availableFrames)
        {
            JsonData::Fail(context + ".frameCount", "must be 1 to " + std::to_string(availableFrames) +
                " (atlas frames after atlasFrameStart).");
        }
        if (settings.LifeTimeMin <= 0.0f)
        {
            JsonData::Fail(context + ".lifeTime", "minimum must be positive.");
        }
        if (settings.MaxParticles < 1)
        {
            JsonData::Fail(context + ".maxParticles", "must be positive.");
        }
        if (settings.SpawnRadiusMin < 0.0f)
        {
            JsonData::Fail(context + ".spawnRadius", "minimum must not be negative.");
        }
        if (settings.SpawnDelayMin < 0.0f)
        {
            JsonData::Fail(context + ".spawnDelay", "minimum must not be negative.");
        }
        if (settings.FadeInEnd < 0.0f || settings.FadeOutStart < settings.FadeInEnd || settings.FadeOutStart > 1.0f)
        {
            JsonData::Fail(context + ".fade", "must satisfy 0 <= fadeInEnd <= fadeOutStart <= 1.");
        }
        if (settings.SpawnInterval < 0.0f)
        {
            JsonData::Fail(context + ".spawnInterval", "must not be negative.");
        }
        if (settings.SpawnCountMin < 0)
        {
            JsonData::Fail(context + ".spawnCountMin", "must not be negative.");
        }
    }

    // requireAll は layerDefaults 用。各層は差分だけを書く。
    void ReadLayer(const Json& object, ParticleEffectLayerData& layer, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"textures", "burstCount", "facing", "velocityDistribution", "velocityMin", "velocityMax",
            "speed", "lifeTime", "startScale", "endScale", "startColor", "endColor", "gravity", "rotation", "rotationSpeed",
            "atlasColumns", "atlasRows", "atlasFrameStart", "atlasPaddingPixels", "frameCount", "randomAtlasFrame", "frameOffset",
            "textureSequence", "animationLoopSeconds", "additive", "useFrameAspectRatio", "spawnInterval", "spawnCount", "maxParticles", "spawnRadius",
            "spawnHeight", "spawnDelay", "fadeInEnd", "fadeOutStart"}, isAllRequired, context);
        if (object.contains("textures"))
        {
            const Json& textures = object.at("textures");
            if (!textures.is_array())
            {
                JsonData::Fail(context + ".textures", "expected an array of paths.");
            }
            std::vector<std::string> paths;
            for (const Json& path : textures)
            {
                if (!path.is_string() || path.get<std::string>().empty())
                {
                    JsonData::Fail(context + ".textures", "expected non-empty path strings.");
                }
                paths.push_back(path.get<std::string>());
            }
            layer.TexturePaths = std::move(paths);
        }
        int burstCount = static_cast<int>(layer.BurstCount);
        JsonData::Read(object, "burstCount", burstCount, context);
        if (burstCount < 0)
        {
            JsonData::Fail(context + ".burstCount", "must not be negative.");
        }
        layer.BurstCount = static_cast<std::size_t>(burstCount);

        ParticleEmitterSettings& settings = layer.Settings;
        JsonData::ReadEnum(object, "facing", settings.Facing,
            {{"billboard", ParticleFacing::Billboard}, {"cross", ParticleFacing::Cross}}, context);
        JsonData::ReadEnum(object, "velocityDistribution", settings.VelocityDistribution,
            {{"AxisRange", ParticleVelocityMode::AxisRange}, {"Sphere", ParticleVelocityMode::Sphere},
            {"Hemisphere", ParticleVelocityMode::Hemisphere}}, context);
        JsonData::Read(object, "velocityMin", settings.VelocityMin, context);
        JsonData::Read(object, "velocityMax", settings.VelocityMax, context);
        ReadRange(object, "speed", settings.SpeedMin, settings.SpeedMax, context);
        ReadRange(object, "lifeTime", settings.LifeTimeMin, settings.LifeTimeMax, context);
        ReadRange(object, "startScale", settings.StartScaleMin, settings.StartScaleMax, context);
        ReadRange(object, "endScale", settings.EndScaleMin, settings.EndScaleMax, context);
        JsonData::Read(object, "startColor", settings.StartColor, context);
        JsonData::Read(object, "endColor", settings.EndColor, context);
        ReadRange(object, "spawnRadius", settings.SpawnRadiusMin, settings.SpawnRadiusMax, context);
        ReadRange(object, "spawnHeight", settings.SpawnHeightMin, settings.SpawnHeightMax, context);
        ReadRange(object, "spawnDelay", settings.SpawnDelayMin, settings.SpawnDelayMax, context);
        JsonData::Read(object, "fadeInEnd", settings.FadeInEnd, context);
        JsonData::Read(object, "fadeOutStart", settings.FadeOutStart, context);
        JsonData::Read(object, "gravity", settings.Gravity, context);
        ReadRange(object, "rotation", settings.RotationMin, settings.RotationMax, context);
        ReadRange(object, "rotationSpeed", settings.RotationSpeedMin, settings.RotationSpeedMax, context);
        JsonData::Read(object, "atlasColumns", settings.AtlasColumns, context);
        JsonData::Read(object, "atlasRows", settings.AtlasRows, context);
        JsonData::Read(object, "atlasFrameStart", settings.AtlasFrameStart, context);
        JsonData::Read(object, "atlasPaddingPixels", settings.AtlasPaddingPixels, context);
        JsonData::Read(object, "frameCount", settings.FrameCount, context);
        JsonData::Read(object, "randomAtlasFrame", settings.IsAtlasFrameRandom, context);
        ReadRange(object, "frameOffset", settings.FrameOffsetMin, settings.FrameOffsetMax, context);
        JsonData::Read(object, "textureSequence", settings.IsTextureSequenceEnabled, context);
        JsonData::ReadNonNegative(object, "animationLoopSeconds", settings.AnimationLoopSeconds, context);
        JsonData::Read(object, "additive", settings.IsAdditive, context);
        JsonData::Read(object, "useFrameAspectRatio", settings.IsFrameAspectRatioUsed, context);
        JsonData::Read(object, "spawnInterval", settings.SpawnInterval, context);
        ReadRange(object, "spawnCount", settings.SpawnCountMin, settings.SpawnCountMax, context);
        int maxParticles = static_cast<int>(settings.MaxParticles);
        JsonData::Read(object, "maxParticles", maxParticles, context);
        if (maxParticles <= 0)
        {
            JsonData::Fail(context + ".maxParticles", "must be positive.");
        }
        settings.MaxParticles = static_cast<std::size_t>(maxParticles);
    }
}

bool ParticleEffectPresets::Load(const std::string& effectName, ParticleEffectData& outData, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "layerDefaults", "layers", "effects"}, true, context);
        ParticleEffectLayerData defaults;
        ReadLayer(JsonData::Object(document, "layerDefaults", context), defaults, true, context + ".layerDefaults");
        // 使うエフェクトに関係なく全ての層を確認し、壊れた層を含む設定ファイルは読み込まない。
        const Json& layers = JsonData::Object(document, "layers", context);
        std::map<std::string, ParticleEffectLayerData> checkedLayers;
        for (const auto& [name, value] : layers.items())
        {
            (void)value;
            const std::string layerContext = context + ".layers." + name;
            ParticleEffectLayerData layer = defaults;
            ReadLayer(JsonData::Object(layers, name.c_str(), context + ".layers"), layer, false, layerContext);
            ValidateLayer(layer, layerContext);
            checkedLayers.emplace(name, std::move(layer));
        }
        const Json& effects = JsonData::Object(document, "effects", context);
        const std::string effectContext = context + ".effects." + effectName;
        if (!effects.contains(effectName))
        {
            JsonData::Fail(context + ".effects", "\"" + effectName + "\" is missing.");
        }
        // エフェクトは自身の再生方法（単発か循環か）と層だけを持つ。いつ始めて止めるかは呼び出し側が決める。
        const Json& effect = JsonData::Object(effects, effectName.c_str(), context + ".effects");
        JsonData::CheckKeys(effect, {"loop", "layers"}, true, effectContext);
        ParticleEffectData data;
        JsonData::Read(effect, "loop", data.IsLooping, effectContext);
        const Json& layerNames = effect.at("layers");
        if (!layerNames.is_array() || layerNames.empty())
        {
            JsonData::Fail(effectContext + ".layers", "expected a non-empty array of layer names.");
        }
        bool isContinuousLayerPresent = false;
        for (const Json& layerName : layerNames)
        {
            if (!layerName.is_string())
            {
                JsonData::Fail(effectContext + ".layers", "expected layer name strings.");
            }
            const std::string name = layerName.get<std::string>();
            const std::map<std::string, ParticleEffectLayerData>::iterator found = checkedLayers.find(name);
            if (found == checkedLayers.end())
            {
                JsonData::Fail(context + ".layers", "\"" + name + "\" is missing.");
            }
            const ParticleEmitterSettings& settings = found->second.Settings;
            const bool isContinuous = settings.SpawnInterval > 0.0f && settings.SpawnCountMax > 0;
            isContinuousLayerPresent = isContinuousLayerPresent || isContinuous;
            data.Layers.push_back(found->second);
        }
        if (data.IsLooping && !isContinuousLayerPresent)
        {
            JsonData::Fail(effectContext + ".loop", "requires at least one layer with spawnInterval and spawnCountMax.");
        }
        outData = std::move(data);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool ParticleEffectPresets::Preload(const std::string& effectName, const std::atomic_bool& cancelled, std::string& error)
{
    if (cancelled.load()) return false;

    ParticleEffectData data;
    if (!Load(effectName, data, error)) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    for (const ParticleEffectLayerData& layer : data.Layers)
    {
        for (const std::string& path : layer.TexturePaths)
        {
            if (cancelled.load() || !resources->LoadTexture(path, error)) return false;
        }
    }
    return !cancelled.load() && resources->LoadShader("shader/SpriteVS.cso", "shader/ParticlePS.cso", error);
}

#if defined(_DEBUG)
bool ParticleEffectPresets::GetEffectNames(std::vector<std::string>& outNames, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        std::vector<std::string> names;
        for (const auto& [name, value] : JsonData::Object(document, "effects", context).items())
        {
            (void)value;
            names.push_back(name);
        }
        outNames = std::move(names);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif
