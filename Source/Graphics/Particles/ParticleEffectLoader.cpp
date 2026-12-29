#include "Graphics/Particles/ParticleEffectLoader.h"

#include <climits>
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>

#include "File/AssetPath.h"
#include "File/JsonData.h"
#include "File/JsonFile.h"
#include "Graphics/Particles/ParticleEffect.h"

#include "Resource/ResourceManager.h"

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 8;

    // ----- 読み取りと検証 -----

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

    void ReadVector2(const Json& object, const char* key, DirectX::SimpleMath::Vector2& value, const std::string& context)
    {
        if (!object.contains(key)) return;

        const Json& array = object.at(key);
        if (!array.is_array() || array.size() != 2 || !array[0].is_number() || !array[1].is_number())
        {
            JsonData::Fail(context + "." + key, "expected an array of two numbers.");
        }
        value = {array[0].get<float>(), array[1].get<float>()};
        if (!std::isfinite(value.x) || !std::isfinite(value.y))
        {
            JsonData::Fail(context + "." + key, "expected finite numbers.");
        }
    }

    bool IsNonNegativeAxes(const DirectX::SimpleMath::Vector3& axes)
    {
        return std::isfinite(axes.x) && std::isfinite(axes.y) && std::isfinite(axes.z) && axes.x >= 0.0f && axes.y >= 0.0f && axes.z >= 0.0f;
    }

    void ValidateEmission(const ParticleEmitterData& emitter, const std::string& context)
    {
        const ParticleEmitterSettings& settings = emitter.Settings;
        if (settings.SpawnCountMin < 0 || settings.SpawnCountMax < settings.SpawnCountMin)
        {
            JsonData::Fail(context + ".spawnCount", "must satisfy 0 <= minimum <= maximum.");
        }
        if (!std::isfinite(settings.SpawnInterval) || settings.SpawnInterval < 0.0f)
        {
            JsonData::Fail(context + ".spawnInterval", "must be a finite, non-negative number.");
        }

        // 連続発射の判定は再生時と同じ。抽選で 0 個になる範囲も使える。
        if (settings.HasContinuousEmission()) return;

        if (settings.SpawnCountMax > 0)
        {
            JsonData::Fail(context + ".spawnInterval", "must exceed " +
                std::to_string(ParticleEmitterSettings::kSpawnIntervalThreshold) + " seconds when spawnCount is positive.");
        }
        if (settings.SpawnInterval > 0.0f)
        {
            JsonData::Fail(context + ".spawnCount", "maximum must be positive when spawnInterval is set.");
        }
        if (emitter.BurstCount == 0)
        {
            JsonData::Fail(context + ".burstCount", "set a positive burstCount or enable continuous emission with spawnInterval and spawnCount.");
        }
    }

    void ValidateTexture(const ParticleEmitterData& emitter, const std::string& context)
    {
        const ParticleEmitterSettings& settings = emitter.Settings;
        if (emitter.TexturePath.empty())
        {
            JsonData::Fail(context + ".texture", "must not be empty.");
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
        const bool isMesh = settings.Facing == ParticleFacing::Mesh;
        if (isMesh == emitter.MeshPath.empty())
        {
            JsonData::Fail(context + ".mesh", isMesh ? "is required when facing is mesh." : "is only used when facing is mesh.");
        }
        const ParticleTextureMode mode = settings.TextureMode;
        const bool isScroll = mode == ParticleTextureMode::Scroll;
        const bool usesMultipleFrames = settings.PlaysAtlasFrames() || mode == ParticleTextureMode::Random;
        if (usesMultipleFrames != (settings.FrameCount > 1))
        {
            JsonData::Fail(context + ".frameCount", usesMultipleFrames ? "must be at least 2 for Random, Once or Loop." : "must be 1 for Static or Scroll.");
        }
        const float maxOffset = settings.PlaysAtlasFrames() ? static_cast<float>(settings.FrameCount - 1) : 0.0f;
        if (!std::isfinite(settings.FrameOffsetMin) || !std::isfinite(settings.FrameOffsetMax) ||
            settings.FrameOffsetMin < 0.0f || settings.FrameOffsetMax < settings.FrameOffsetMin || settings.FrameOffsetMax > maxOffset)
        {
            JsonData::Fail(context + ".frameOffset", "must be between 0 and " + std::to_string(maxOffset) + ".");
        }
        if (mode == ParticleTextureMode::Loop)
        {
            if (!std::isfinite(settings.AnimationLoopSeconds) || settings.AnimationLoopSeconds <= 0.0f)
            {
                JsonData::Fail(context + ".animationLoopSeconds", "must be positive for Loop.");
            }
        }
        else if (settings.AnimationLoopSeconds != 0.0f)
        {
            JsonData::Fail(context + ".animationLoopSeconds", "only used by Loop.");
        }
        if (!std::isfinite(settings.UvScroll.x) || !std::isfinite(settings.UvScroll.y))
        {
            JsonData::Fail(context + ".uvScroll", "expected finite numbers.");
        }
        if (!isScroll && settings.UvScroll != DirectX::SimpleMath::Vector2::Zero)
        {
            JsonData::Fail(context + ".uvScroll", "only used by Scroll.");
        }
        const bool isSingleFrame = settings.AtlasColumns == 1 && settings.AtlasRows == 1 && settings.AtlasPaddingPixels == 0;
        if (isScroll && !isSingleFrame)
        {
            JsonData::Fail(context + ".textureMode", "Scroll requires atlasColumns 1, atlasRows 1 and atlasPaddingPixels 0.");
        }
        // モデルは自身の UV で画像を貼るため、アトラスのコマは使わない。
        if (isMesh && !isSingleFrame)
        {
            JsonData::Fail(context + ".facing", "mesh requires atlasColumns 1, atlasRows 1 and atlasPaddingPixels 0.");
        }
        if (settings.IsAtlasRowRandom)
        {
            // 行の中だけでコマを進めるため、開始位置は左上、コマ数は一行に収める。
            if (settings.AtlasFrameStart != 0)
            {
                JsonData::Fail(context + ".randomAtlasRow", "requires atlasFrameStart 0.");
            }
            if (settings.FrameCount > settings.AtlasColumns)
            {
                JsonData::Fail(context + ".randomAtlasRow", "requires frameCount not greater than atlasColumns.");
            }
            if (mode == ParticleTextureMode::Random || settings.AtlasRows < 2)
            {
                JsonData::Fail(context + ".randomAtlasRow", "requires multiple rows and cannot be combined with Random.");
            }
        }
    }

    // 初期値だけでは発射できないため、各発射元の差分を反映してから確認する。
    void ValidateEmitterData(const ParticleEmitterData& emitter, const std::string& context)
    {
        ValidateEmission(emitter, context);
        ValidateTexture(emitter, context);

        const ParticleEmitterSettings& settings = emitter.Settings;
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
        if (!IsNonNegativeAxes(settings.StartScaleAxes))
        {
            JsonData::Fail(context + ".startScaleAxes", "must be three non-negative numbers.");
        }
        if (!IsNonNegativeAxes(settings.EndScaleAxes))
        {
            JsonData::Fail(context + ".endScaleAxes", "must be three non-negative numbers.");
        }
    }

    // requireAll は emitterDefaults 用。各発射元は差分だけを書く。
    void ReadEmitterData(const Json& object, ParticleEmitterData& emitter, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {
            "burstCount", "spawnInterval", "spawnCount", "lifeTime", "spawnDelay", "spawnAxis", "spawnRadius", "spawnHeight", "maxParticles",
            "facing", "mesh", "triPlaneRotationDegrees",
            "velocityDistribution", "velocityMin", "velocityMax", "speed", "gravity", "drag", "followSeconds", "inheritVelocity", "followGround",
            "startScale", "endScale", "scaleCurve", "startScaleAxes", "endScaleAxes", "useFrameAspectRatio", "velocityStretch", "rotation", "rotationSpeed",
            "texture", "atlasColumns", "atlasRows", "atlasFrameStart", "frameCount", "atlasPaddingPixels", "textureMode", "randomAtlasRow", "frameOffset", "animationLoopSeconds", "uvScroll",
            "startColor", "endColor", "fadeInEnd", "fadeOutStart", "alphaCurve", "additive", "softDistance", "sandTint"}, isAllRequired, context);
        JsonData::Read(object, "texture", emitter.TexturePath, context);
        int burstCount = static_cast<int>(emitter.BurstCount);
        JsonData::Read(object, "burstCount", burstCount, context);
        if (burstCount < 0)
        {
            JsonData::Fail(context + ".burstCount", "must not be negative.");
        }
        emitter.BurstCount = static_cast<std::size_t>(burstCount);

        ParticleEmitterSettings& settings = emitter.Settings;
        JsonData::ReadEnum(object, "facing", settings.Facing,
            {{"cameraPlane", ParticleFacing::CameraPlane},
            {"cross", ParticleFacing::Cross}, {"velocity", ParticleFacing::Velocity}, {"mesh", ParticleFacing::Mesh}, {"directional", ParticleFacing::Directional},
            {"ground", ParticleFacing::Ground}, {"triPlane", ParticleFacing::TriPlane}}, context);
        JsonData::Read(object, "mesh", emitter.MeshPath, context);
        JsonData::ReadNonNegative(object, "drag", settings.Drag, context);
        const std::initializer_list<std::pair<const char*, ParticleCurve>> curves =
            {{"linear", ParticleCurve::Linear}, {"easeIn", ParticleCurve::EaseIn}, {"easeOut", ParticleCurve::EaseOut},
            {"smoothStep", ParticleCurve::SmoothStep}};
        JsonData::ReadEnum(object, "scaleCurve", settings.ScaleCurve, curves, context);
        JsonData::ReadEnum(object, "alphaCurve", settings.AlphaCurve, curves, context);
        JsonData::Read(object, "startScaleAxes", settings.StartScaleAxes, context);
        JsonData::Read(object, "endScaleAxes", settings.EndScaleAxes, context);
        JsonData::Read(object, "triPlaneRotationDegrees", settings.TriPlaneRotationDegrees, context);
        JsonData::ReadNonNegative(object, "velocityStretch", settings.VelocityStretch, context);
        ReadVector2(object, "uvScroll", settings.UvScroll, context);
        JsonData::ReadNonNegative(object, "softDistance", settings.SoftDistance, context);
        JsonData::Read(object, "followGround", settings.IsGroundFollowEnabled, context);
        JsonData::ReadNonNegative(object, "followSeconds", settings.FollowSeconds, context);
        JsonData::ReadNonNegative(object, "inheritVelocity", settings.InheritVelocity, context);
        JsonData::ReadEnum(object, "velocityDistribution", settings.VelocityDistribution,
            {{"AxisRange", ParticleVelocityMode::AxisRange}, {"Sphere", ParticleVelocityMode::Sphere}}, context);
        JsonData::Read(object, "velocityMin", settings.VelocityMin, context);
        JsonData::Read(object, "velocityMax", settings.VelocityMax, context);
        ReadRange(object, "speed", settings.SpeedMin, settings.SpeedMax, context);
        ReadRange(object, "lifeTime", settings.LifeTimeMin, settings.LifeTimeMax, context);
        ReadRange(object, "startScale", settings.StartScaleMin, settings.StartScaleMax, context);
        ReadRange(object, "endScale", settings.EndScaleMin, settings.EndScaleMax, context);
        JsonData::Read(object, "startColor", settings.StartColor, context);
        JsonData::Read(object, "endColor", settings.EndColor, context);
        JsonData::ReadEnum(object, "spawnAxis", settings.SpawnAxis,
            {{"X", ParticleSpawnAxis::X}, {"Y", ParticleSpawnAxis::Y}, {"Z", ParticleSpawnAxis::Z}}, context);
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
        JsonData::ReadEnum(object, "textureMode", settings.TextureMode,
            {{"Static", ParticleTextureMode::Static}, {"Random", ParticleTextureMode::Random}, {"Once", ParticleTextureMode::Once},
            {"Loop", ParticleTextureMode::Loop}, {"Scroll", ParticleTextureMode::Scroll}}, context);
        JsonData::Read(object, "randomAtlasRow", settings.IsAtlasRowRandom, context);
        ReadRange(object, "frameOffset", settings.FrameOffsetMin, settings.FrameOffsetMax, context);
        JsonData::ReadNonNegative(object, "animationLoopSeconds", settings.AnimationLoopSeconds, context);
        JsonData::Read(object, "additive", settings.IsAdditive, context);
        JsonData::Read(object, "sandTint", settings.IsSandTintEnabled, context);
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

    // 使うエフェクトに関係なく全ての発射元を確認し、壊れた発射元を含む設定ファイルは読み込まない。
    std::map<std::string, ParticleEmitterData> ReadCheckedEmitters(const Json& document, const std::string& context, ParticleEmitterData& outDefaults)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "emitterDefaults", "emitters", "effects"}, true, context);
        ParticleEmitterData defaults;
        const Json& baseEmitter = JsonData::Object(document, "emitterDefaults", context);
        ReadEmitterData(baseEmitter, defaults, true, context + ".emitterDefaults");
        outDefaults = defaults;
        const Json& emitters = JsonData::Object(document, "emitters", context);
        std::map<std::string, ParticleEmitterData> checkedEmitters;
        for (const auto& [name, value] : emitters.items())
        {
            (void)value;
            const std::string emitterContext = context + ".emitters." + name;
            ParticleEmitterData emitter = defaults;
            emitter.Name = name;
            ReadEmitterData(JsonData::Object(emitters, name.c_str(), context + ".emitters"), emitter, false, emitterContext);
            ValidateEmitterData(emitter, emitterContext);
            checkedEmitters.emplace(name, std::move(emitter));
        }
        return checkedEmitters;
    }

    // 全ての発射元と、各エフェクトで使う発射元の並びを読む。
    ParticleEffectLoader::Document ReadDocument(const Json& document, const std::string& context)
    {
        ParticleEffectLoader::Document result;
        result.Emitters = ReadCheckedEmitters(document, context, result.EmitterDefaults);
        const Json& effects = JsonData::Object(document, "effects", context);
        for (const auto& [name, value] : effects.items())
        {
            (void)value;
            const std::string effectContext = context + ".effects." + name;
            const Json& effect = JsonData::Object(effects, name.c_str(), context + ".effects");
            JsonData::CheckKeys(effect, {"emitters"}, true, effectContext);
            ParticleEffectLoader::EffectDefinition definition;
            const Json& emitterNames = effect.at("emitters");
            if (!emitterNames.is_array() || emitterNames.empty())
            {
                JsonData::Fail(effectContext + ".emitters", "expected a non-empty array of emitter names.");
            }
            for (const Json& emitterName : emitterNames)
            {
                if (!emitterName.is_string())
                {
                    JsonData::Fail(effectContext + ".emitters", "expected emitter name strings.");
                }
                definition.EmitterNames.push_back(emitterName.get<std::string>());
            }
            result.Effects.emplace(name, std::move(definition));
        }
        return result;
    }

    // 構成どおりに発射元を並べ、一つでも連続発射があれば停止まで再生する。
    ParticleEffectData BuildEffectData(const ParticleEffectLoader::Document& document, const std::string& effectName, const std::string& context)
    {
        const auto effect = document.Effects.find(effectName);
        if (effect == document.Effects.end())
        {
            JsonData::Fail(context + ".effects", "\"" + effectName + "\" is missing.");
        }
        if (effect->second.EmitterNames.empty())
        {
            JsonData::Fail(context + ".effects." + effectName + ".emitters", "needs at least one emitter.");
        }
        ParticleEffectData data;
#if defined(_DEBUG)
        data.DebugEffectName = effectName;
#endif
        for (const std::string& name : effect->second.EmitterNames)
        {
            const auto found = document.Emitters.find(name);
            if (found == document.Emitters.end())
            {
                JsonData::Fail(context + ".emitters", "\"" + name + "\" is missing.");
            }
            if (found->second.Settings.HasContinuousEmission()) data.IsLooping = true;
            data.Emitters.push_back(found->second);
        }
        return data;
    }

    // ----- 書き込み（Debug のみ） -----

#if defined(_DEBUG)
    nlohmann::ordered_json RangeJson(float minValue, float maxValue)
    {
        if (minValue == maxValue) return JsonData::Number(minValue);
        return nlohmann::ordered_json::array({JsonData::Number(minValue), JsonData::Number(maxValue)});
    }

    nlohmann::ordered_json RangeJson(int minValue, int maxValue)
    {
        if (minValue == maxValue) return minValue;
        return nlohmann::ordered_json::array({minValue, maxValue});
    }

    // ReadEmitterData の逆。emitterDefaults と同じ値の鍵は消し、違う値だけを書く。
    void WriteEmitterData(nlohmann::ordered_json& entry, const nlohmann::ordered_json& defaults, const ParticleEmitterData& emitter)
    {
        using JsonData::Number;
        using JsonData::Numbers;
        using JsonData::WriteDiff;
        const ParticleEmitterSettings& s = emitter.Settings;
        constexpr const char* kSpawnAxes[] = {"X", "Y", "Z"};
        constexpr const char* kFacings[] = {"cameraPlane", "cross", "velocity", "mesh", "directional", "ground", "triPlane"};
        constexpr const char* kCurves[] = {"linear", "easeIn", "easeOut", "smoothStep"};
        constexpr const char* kTextureModes[] = {"Static", "Random", "Once", "Loop", "Scroll"};
        constexpr const char* kVelocityModes[] = {"AxisRange", "Sphere"};
        // 発射
        WriteDiff(entry, defaults, "burstCount", static_cast<int>(emitter.BurstCount));
        WriteDiff(entry, defaults, "spawnInterval", Number(s.SpawnInterval));
        WriteDiff(entry, defaults, "spawnCount", RangeJson(s.SpawnCountMin, s.SpawnCountMax));
        WriteDiff(entry, defaults, "lifeTime", RangeJson(s.LifeTimeMin, s.LifeTimeMax));
        WriteDiff(entry, defaults, "spawnDelay", RangeJson(s.SpawnDelayMin, s.SpawnDelayMax));
        WriteDiff(entry, defaults, "spawnAxis", kSpawnAxes[static_cast<int>(s.SpawnAxis)]);
        WriteDiff(entry, defaults, "spawnRadius", RangeJson(s.SpawnRadiusMin, s.SpawnRadiusMax));
        WriteDiff(entry, defaults, "spawnHeight", RangeJson(s.SpawnHeightMin, s.SpawnHeightMax));
        WriteDiff(entry, defaults, "maxParticles", static_cast<int>(s.MaxParticles));

        // 形状
        WriteDiff(entry, defaults, "facing", kFacings[static_cast<int>(s.Facing)]);
        WriteDiff(entry, defaults, "mesh", emitter.MeshPath);
        WriteDiff(entry, defaults, "triPlaneRotationDegrees", Numbers(s.TriPlaneRotationDegrees));

        // 移動
        WriteDiff(entry, defaults, "velocityDistribution", kVelocityModes[static_cast<int>(s.VelocityDistribution)]);
        WriteDiff(entry, defaults, "velocityMin", Numbers(s.VelocityMin));
        WriteDiff(entry, defaults, "velocityMax", Numbers(s.VelocityMax));
        WriteDiff(entry, defaults, "speed", RangeJson(s.SpeedMin, s.SpeedMax));
        WriteDiff(entry, defaults, "gravity", Number(s.Gravity));
        WriteDiff(entry, defaults, "drag", Number(s.Drag));
        WriteDiff(entry, defaults, "followSeconds", Number(s.FollowSeconds));
        WriteDiff(entry, defaults, "inheritVelocity", Number(s.InheritVelocity));
        WriteDiff(entry, defaults, "followGround", s.IsGroundFollowEnabled);

        // 大きさと回転
        WriteDiff(entry, defaults, "startScale", RangeJson(s.StartScaleMin, s.StartScaleMax));
        WriteDiff(entry, defaults, "endScale", RangeJson(s.EndScaleMin, s.EndScaleMax));
        WriteDiff(entry, defaults, "scaleCurve", kCurves[static_cast<int>(s.ScaleCurve)]);
        WriteDiff(entry, defaults, "startScaleAxes", Numbers(s.StartScaleAxes));
        WriteDiff(entry, defaults, "endScaleAxes", Numbers(s.EndScaleAxes));
        WriteDiff(entry, defaults, "useFrameAspectRatio", s.IsFrameAspectRatioUsed);
        WriteDiff(entry, defaults, "velocityStretch", Number(s.VelocityStretch));
        WriteDiff(entry, defaults, "rotation", RangeJson(s.RotationMin, s.RotationMax));
        WriteDiff(entry, defaults, "rotationSpeed", RangeJson(s.RotationSpeedMin, s.RotationSpeedMax));

        // 画像
        WriteDiff(entry, defaults, "texture", emitter.TexturePath);
        WriteDiff(entry, defaults, "atlasColumns", s.AtlasColumns);
        WriteDiff(entry, defaults, "atlasRows", s.AtlasRows);
        WriteDiff(entry, defaults, "atlasFrameStart", s.AtlasFrameStart);
        WriteDiff(entry, defaults, "frameCount", s.FrameCount);
        WriteDiff(entry, defaults, "atlasPaddingPixels", s.AtlasPaddingPixels);
        WriteDiff(entry, defaults, "textureMode", kTextureModes[static_cast<int>(s.TextureMode)]);
        WriteDiff(entry, defaults, "randomAtlasRow", s.IsAtlasRowRandom);
        WriteDiff(entry, defaults, "frameOffset", RangeJson(s.FrameOffsetMin, s.FrameOffsetMax));
        WriteDiff(entry, defaults, "animationLoopSeconds", Number(s.AnimationLoopSeconds));
        WriteDiff(entry, defaults, "uvScroll", nlohmann::ordered_json::array({Number(s.UvScroll.x), Number(s.UvScroll.y)}));

        // 色と合成
        WriteDiff(entry, defaults, "startColor", Numbers(s.StartColor));
        WriteDiff(entry, defaults, "endColor", Numbers(s.EndColor));
        WriteDiff(entry, defaults, "fadeInEnd", Number(s.FadeInEnd));
        WriteDiff(entry, defaults, "fadeOutStart", Number(s.FadeOutStart));
        WriteDiff(entry, defaults, "alphaCurve", kCurves[static_cast<int>(s.AlphaCurve)]);
        WriteDiff(entry, defaults, "additive", s.IsAdditive);
        WriteDiff(entry, defaults, "softDistance", Number(s.SoftDistance));
        WriteDiff(entry, defaults, "sandTint", s.IsSandTintEnabled);
    }
#endif
}

// ===== 読み込み =====

bool ParticleEffectLoader::Load(const std::string& effectName, ParticleEffectData& outData, std::string& error)
{
    error.clear();
    try
    {
        outData = BuildEffectData(ReadDocument(JsonData::LoadAsset(kPath), kPath), effectName, kPath);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

std::unique_ptr<ParticleEffect> ParticleEffectLoader::Create(const std::string& effectName, std::string& error)
{
    ParticleEffectData data;
    std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
    if (!Load(effectName, data, error) || !effect->Initialize(data, error)) return nullptr;

    return effect;
}

bool ParticleEffectLoader::Preload(const std::string& effectName, const std::atomic_bool& cancelled, std::string& error)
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
    for (const ParticleEmitterData& emitter : data.Emitters)
    {
        if (cancelled.load() || !resources->LoadTexture(emitter.TexturePath, error)) return false;
        if (!emitter.MeshPath.empty() && (cancelled.load() || !resources->LoadModel(emitter.MeshPath, error))) return false;
    }
    return !cancelled.load() && resources->LoadShader("shader/ParticleEffectVS.cso", "shader/ParticleEffectPS.cso", error);
}

// ===== 編集用（Debug のみ） =====

#if defined(_DEBUG)
bool ParticleEffectLoader::LoadDocument(Document& outDocument, std::string& error)
{
    error.clear();
    try
    {
        outDocument = ReadDocument(JsonData::LoadAsset(kPath), kPath);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool ParticleEffectLoader::BuildEffect(const Document& document, const std::string& effectName, ParticleEffectData& outData, std::string& error)
{
    error.clear();
    try
    {
        // 未保存の編集内容には、読み込み後に変更された値が含まれる。
        ParticleEffectData data = BuildEffectData(document, effectName, kPath);
        for (const ParticleEmitterData& emitter : data.Emitters)
        {
            ValidateEmitterData(emitter, std::string(kPath) + ".emitters." + emitter.Name);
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

bool ParticleEffectLoader::CheckEmitterData(const ParticleEmitterData& emitter, std::string& error)
{
    error.clear();
    try
    {
        ValidateEmitterData(emitter, std::string(kPath) + ".emitters." + emitter.Name);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool ParticleEffectLoader::SaveDocument(const Document& document, std::string& error)
{
    error.clear();
    try
    {
        // 書く前に全ての発射元とエフェクトを確認し、読み込めないファイルを残さない。
        for (const auto& [name, emitter] : document.Emitters)
        {
            ValidateEmitterData(emitter, std::string(kPath) + ".emitters." + name);
        }
        for (const auto& [name, effect] : document.Effects)
        {
            BuildEffectData(document, name, kPath);
        }
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json file = JsonFile::LoadOrdered(path);
        // 編集中に旧形式のファイルへ差し替わっていたら、新旧の鍵が混ざらないよう書かない。
        if (!file.contains("formatVersion") || file["formatVersion"] != kFormatVersion)
        {
            JsonData::Fail(std::string(kPath) + ".formatVersion", "expected " + std::to_string(kFormatVersion) + ".");
        }
        const nlohmann::ordered_json& defaults = file.at("emitterDefaults");
        // 文書から除かれた項目を消してから書く。残る項目はファイル内の順を保ち、新しい項目は末尾に付く。
        const auto eraseMissing = [](nlohmann::ordered_json& section, const auto& keep)
        {
            std::vector<std::string> removed;
            for (const auto& [name, value] : section.items())
            {
                (void)value;
                if (!keep.contains(name)) removed.push_back(name);
            }
            for (const std::string& name : removed) section.erase(name);
        };
        eraseMissing(file["emitters"], document.Emitters);
        eraseMissing(file["effects"], document.Effects);
        for (const auto& [name, emitter] : document.Emitters)
        {
            nlohmann::ordered_json& entry = file["emitters"][name];
            // 新しく設定した項目も編集画面の順で並べる。
            entry = nlohmann::ordered_json::object();
            WriteEmitterData(entry, defaults, emitter);
        }
        for (const auto& [name, effect] : document.Effects)
        {
            file["effects"][name] = {{"emitters", effect.EmitterNames}};
        }
        JsonFile::Save(path, file);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif
