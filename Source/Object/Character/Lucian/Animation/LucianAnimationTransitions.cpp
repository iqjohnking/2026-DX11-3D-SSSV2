#include "Object/Character/Lucian/Animation/LucianAnimationTransitions.h"

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "File/JsonData.h"
#include "File/JsonFile.h"

#include "Math/MathUtil.h"

#include "Object/Character/Lucian/Action/LucianActionTable.h"

#include "File/AssetPath.h"

namespace
{
    using State = LucianAnimationState;
    // 状態名はAnimationの表（LucianActionTable::kAnimations）から引く。
    using LucianActionTable::kAnimations;
    // 3 で時刻の鍵名を単位つき（exitClipRatio／targetStartClipRatio）にした。
    constexpr int kFormatVersion = 3;

    State ReadState(const nlohmann::json& object, const char* key, const std::string& context)
    {
        std::string name;
        JsonData::Read(object, key, name, context);
        for (std::size_t index = 0; index < std::size(kAnimations); ++index)
        {
            if (name == kAnimations[index].Name)
            {
                return static_cast<State>(index);
            }
        }
        JsonData::Fail(context + "." + key, "unknown animation state \"" + name + "\".");
    }

    // 既定値と組み合わせで共通の項目を読む。組み合わせだけが from／to と目標の開始位置を持つ。
    AnimationTransitionSettings ReadSettings(const nlohmann::json& object, bool isPair, const std::string& context)
    {
        if (isPair)
        {
            JsonData::CheckKeys(object, {"from", "to", "startMode", "exitClipRatio", "blendSeconds", "curve",
                "preserveCurrentPose", "targetStartClipRatio"}, true, context);
        }
        else
        {
            JsonData::CheckKeys(object, {"startMode", "exitClipRatio", "blendSeconds", "curve", "preserveCurrentPose"},
                true, context);
        }
        AnimationTransitionSettings settings;
        JsonData::ReadEnum(object, "startMode", settings.StartMode, {{"Immediate", AnimationTransitionStartMode::Immediate},
            {"EarlyExitTime", AnimationTransitionStartMode::EarlyExit}, {"BeforeActionEnd", AnimationTransitionStartMode::BeforeActionEnd}}, context);
        JsonData::Read(object, "exitClipRatio", settings.ExitClipRatio, context);
        JsonData::Read(object, "blendSeconds", settings.BlendSeconds, context);
        JsonData::ReadEnum(object, "curve", settings.Curve, {{"Linear", Animator::BlendCurve::Linear},
            {"SmoothStep", Animator::BlendCurve::SmoothStep}}, context);
        JsonData::Read(object, "preserveCurrentPose", settings.IsCurrentPosePreserved, context);
        if (isPair)
        {
            JsonData::Read(object, "targetStartClipRatio", settings.TargetStartClipRatio, context);
        }
        // 既定値は全ての組み合わせに及ぶ。動作の終わりの前に先に混ぜるのは、組み合わせごとに選んだ場合だけにする。
        else if (settings.StartMode == AnimationTransitionStartMode::BeforeActionEnd)
        {
            JsonData::Fail(context + ".startMode", "BeforeActionEnd is only allowed on a from/to pair, not in defaults.");
        }
        if (!LucianAnimationTransitions::IsValid(settings))
        {
            JsonData::Fail(context, "exitClipRatio and targetStartClipRatio must be 0 to 1; blendSeconds must not be negative.");
        }
        return settings;
    }

#if defined(_DEBUG)
    // 開始時機 → 混合方法の順に書く。組み合わせではこの前に from／to、後に目標の開始位置を置く。
    void WriteSettings(nlohmann::ordered_json& object, const AnimationTransitionSettings& settings)
    {
        constexpr const char* kStartModes[] = {"Immediate", "EarlyExitTime", "BeforeActionEnd"};
        object["startMode"] = kStartModes[static_cast<int>(settings.StartMode)];
        object["exitClipRatio"] = JsonData::Number(settings.ExitClipRatio);
        object["blendSeconds"] = JsonData::Number(settings.BlendSeconds);
        object["curve"] = (settings.Curve == Animator::BlendCurve::SmoothStep) ? "SmoothStep" : "Linear";
        object["preserveCurrentPose"] = settings.IsCurrentPosePreserved;
    }
#endif
}

bool LucianAnimationTransitions::IsValid(const AnimationTransitionSettings& settings)
{
    return MathUtil::IsInUnitRange(settings.ExitClipRatio) && MathUtil::IsInUnitRange(settings.TargetStartClipRatio) &&
        std::isfinite(settings.BlendSeconds) && settings.BlendSeconds >= 0.0f &&
        (settings.StartMode == AnimationTransitionStartMode::Immediate || settings.StartMode == AnimationTransitionStartMode::EarlyExit ||
            settings.StartMode == AnimationTransitionStartMode::BeforeActionEnd) &&
        (settings.Curve == Animator::BlendCurve::Linear || settings.Curve == Animator::BlendCurve::SmoothStep);
}

const char* LucianAnimationTransitions::GetAnimationStateName(State animationState)
{
    const std::size_t index = static_cast<std::size_t>(animationState);
    if (index < std::size(kAnimations))
    {
        return kAnimations[index].Name;
    }
    return "Unknown";
}

std::optional<AnimationTransitionSettings> LucianAnimationTransitions::Find(State fromAnimation, State toAnimation) const
{
    const std::map<std::pair<State, State>, AnimationTransitionSettings>::const_iterator found = m_Overrides.find({fromAnimation, toAnimation});
    if (found == m_Overrides.end())
    {
        return std::nullopt;
    }
    return found->second;
}

bool LucianAnimationTransitions::Set(State fromAnimation, State toAnimation, const AnimationTransitionSettings& settings)
{
    if (static_cast<std::size_t>(fromAnimation) >= std::size(kAnimations) ||
        static_cast<std::size_t>(toAnimation) >= std::size(kAnimations) || fromAnimation == toAnimation || !IsValid(settings)) return false;
    m_Overrides[{fromAnimation, toAnimation}] = settings;
    return true;
}

bool LucianAnimationTransitions::SetDefaults(const AnimationTransitionSettings& settings)
{
    if (!IsValid(settings) || settings.StartMode == AnimationTransitionStartMode::BeforeActionEnd) return false;

    m_Defaults = settings;
    // 既定の目標開始位置はAction側の再生範囲に従うため保持しない。
    m_Defaults.TargetStartClipRatio = 0.0f;
    return true;
}

bool LucianAnimationTransitions::Load(const std::string& assetPath, std::string& error)
{
    error.clear();
    try
    {
        const std::string& context = assetPath;
        const nlohmann::json document = JsonData::LoadAsset(assetPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "transitions"}, true, context);
        LucianAnimationTransitions candidate;
        candidate.m_Defaults = ReadSettings(JsonData::Object(document, "defaults", context), false, context + ".defaults");
        const nlohmann::json& transitions = document.at("transitions");
        if (!transitions.is_array())
        {
            JsonData::Fail(context + ".transitions", "expected an array.");
        }
        for (std::size_t index = 0; index < transitions.size(); ++index)
        {
            const nlohmann::json& entry = transitions[index];
            const std::string entryContext = context + ".transitions[" + std::to_string(index) + "]";
            const AnimationTransitionSettings settings = ReadSettings(entry, true, entryContext);
            const State fromAnimation = ReadState(entry, "from", entryContext);
            const State toAnimation = ReadState(entry, "to", entryContext);
            if (fromAnimation == toAnimation)
            {
                JsonData::Fail(entryContext, "from and to must be different states.");
            }
            if (candidate.Find(fromAnimation, toAnimation))
            {
                JsonData::Fail(entryContext, "duplicate transition pair.");
            }
            candidate.m_Overrides[{fromAnimation, toAnimation}] = settings;
        }
        // 全項目が正しい場合だけ反映し、失敗時は設定と原本を保持する。
        *this = std::move(candidate);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

#if defined(_DEBUG)
bool LucianAnimationTransitions::Save(const std::string& assetPath, std::string& error) const
{
    error.clear();
    try
    {
        nlohmann::ordered_json defaults;
        WriteSettings(defaults, m_Defaults);
        // 組み合わせ → 開始時機 → 混合方法 → 目標の開始位置の順に書き、読みやすさを保つ。
        nlohmann::ordered_json transitions = nlohmann::ordered_json::array();
        for (const auto& [pair, settings] : m_Overrides)
        {
            nlohmann::ordered_json entry;
            entry["from"] = GetAnimationStateName(pair.first);
            entry["to"] = GetAnimationStateName(pair.second);
            WriteSettings(entry, settings);
            entry["targetStartClipRatio"] = JsonData::Number(settings.TargetStartClipRatio);
            transitions.push_back(std::move(entry));
        }
        nlohmann::ordered_json document;
        document["formatVersion"] = kFormatVersion;
        document["defaults"] = std::move(defaults);
        document["transitions"] = std::move(transitions);
        JsonFile::Save(AssetPath::ResolveFilePath(assetPath), document);
        return true;
    }
    catch (const std::exception& exception) { error = assetPath + ": " + exception.what(); return false; }
}
#endif
