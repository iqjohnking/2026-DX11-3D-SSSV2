#include "LucianAnimationTransitions.h"

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include "JsonData.h"
#include "JsonFile.h"
#include "MathUtil.h"
#include "ResourceManager.h"

namespace
{
    using State = LucianAnimationState;
    constexpr const char* kStateNames[] =
    {
        "Idle", "CombatIdle", "Walk", "Jog", "Run", "RunTurn180", "DashForward", "DashBackward",
        "AttackA", "AttackARecovery", "AttackB", "AttackBRecovery", "AttackC", "JumpStart", "AirIdle", "Land",
        "HeavyAttack", "AirHeavyAttack",
    };
    static_assert(std::size(kStateNames) == static_cast<std::size_t>(State::Count));
    // 3 で時刻の鍵名を単位つき（exitClipRatio／targetStartClipRatio）にした。
    constexpr int kFormatVersion = 3;

    State ReadState(const nlohmann::json& object, const char* key, const std::string& context)
    {
        std::string name;
        JsonData::Read(object, key, name, context);
        for (std::size_t index = 0; index < std::size(kStateNames); ++index)
            if (name == kStateNames[index])
            {
                return static_cast<State>(index);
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
            {"EarlyExitTime", AnimationTransitionStartMode::EarlyExitTime}}, context);
        JsonData::Read(object, "exitClipRatio", settings.ExitTimeStart, context);
        JsonData::Read(object, "blendSeconds", settings.BlendSeconds, context);
        JsonData::ReadEnum(object, "curve", settings.Curve, {{"Linear", Animator::BlendCurve::Linear},
            {"SmoothStep", Animator::BlendCurve::SmoothStep}}, context);
        JsonData::Read(object, "preserveCurrentPose", settings.IsCurrentPosePreserved, context);
        if (isPair)
        {
            JsonData::Read(object, "targetStartClipRatio", settings.TargetStartNormalizedTime, context);
        }
        if (!LucianAnimationTransitions::IsValid(settings))
        {
            JsonData::Fail(context, "exitClipRatio and targetStartClipRatio must be 0 to 1; blendSeconds must not be negative.");
        }
        return settings;
    }

#if defined(_DEBUG)
    std::filesystem::path Resolve(const std::string& path)
    {
        std::string resolved, error;
        if (!ResourceManager::ResolvePath(path, resolved, error))
        {
            throw std::runtime_error(error);
        }
        return std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
    }

    // 開始時機 → 混合方法の順に書く。組み合わせではこの前に from／to、後に目標の開始位置を置く。
    void WriteSettings(nlohmann::ordered_json& object, const AnimationTransitionSettings& settings)
    {
        object["startMode"] = (settings.StartMode == AnimationTransitionStartMode::EarlyExitTime) ? "EarlyExitTime" : "Immediate";
        object["exitClipRatio"] = JsonData::Number(settings.ExitTimeStart);
        object["blendSeconds"] = JsonData::Number(settings.BlendSeconds);
        object["curve"] = (settings.Curve == Animator::BlendCurve::SmoothStep) ? "SmoothStep" : "Linear";
        object["preserveCurrentPose"] = settings.IsCurrentPosePreserved;
    }
#endif
}

bool LucianAnimationTransitions::IsValid(const AnimationTransitionSettings& settings)
{
    return MathUtil::IsInUnitRange(settings.ExitTimeStart) && MathUtil::IsInUnitRange(settings.TargetStartNormalizedTime) &&
        std::isfinite(settings.BlendSeconds) && settings.BlendSeconds >= 0.0f &&
        (settings.StartMode == AnimationTransitionStartMode::Immediate || settings.StartMode == AnimationTransitionStartMode::EarlyExitTime) &&
        (settings.Curve == Animator::BlendCurve::Linear || settings.Curve == Animator::BlendCurve::SmoothStep);
}

const char* LucianAnimationTransitions::GetStateName(State state)
{
    const std::size_t index = static_cast<std::size_t>(state);
    return (index < std::size(kStateNames)) ? kStateNames[index] : "Unknown";
}

std::optional<AnimationTransitionSettings> LucianAnimationTransitions::Find(State from, State to) const
{
    const std::map<std::pair<State, State>, AnimationTransitionSettings>::const_iterator found = m_Overrides.find({from, to});
    return (found == m_Overrides.end()) ? std::nullopt : std::optional(found->second);
}

bool LucianAnimationTransitions::Set(State from, State to, const AnimationTransitionSettings& settings)
{
    if (static_cast<std::size_t>(from) >= std::size(kStateNames) ||
        static_cast<std::size_t>(to) >= std::size(kStateNames) || from == to || !IsValid(settings)) return false;
    m_Overrides[{from, to}] = settings;
    return true;
}

bool LucianAnimationTransitions::SetDefaults(const AnimationTransitionSettings& settings)
{
    if (!IsValid(settings)) return false;
    m_Defaults = settings;
    // 既定の目標開始位置は動作側の再生範囲に従うため保持しない。
    m_Defaults.TargetStartNormalizedTime = 0.0f;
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
            const State from = ReadState(entry, "from", entryContext);
            const State to = ReadState(entry, "to", entryContext);
            if (from == to)
            {
                JsonData::Fail(entryContext, "from and to must be different states.");
            }
            if (candidate.Find(from, to))
            {
                JsonData::Fail(entryContext, "duplicate transition pair.");
            }
            candidate.m_Overrides[{from, to}] = settings;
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
            entry["from"] = GetStateName(pair.first);
            entry["to"] = GetStateName(pair.second);
            WriteSettings(entry, settings);
            entry["targetStartClipRatio"] = JsonData::Number(settings.TargetStartNormalizedTime);
            transitions.push_back(std::move(entry));
        }
        nlohmann::ordered_json document;
        document["formatVersion"] = kFormatVersion;
        document["defaults"] = std::move(defaults);
        document["transitions"] = std::move(transitions);
        JsonFile::Save(Resolve(assetPath), document);
        return true;
    }
    catch (const std::exception& exception) { error = assetPath + ": " + exception.what(); return false; }
}
#endif
