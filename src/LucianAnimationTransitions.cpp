#include "LucianAnimationTransitions.h"

#include <cmath>
#include <filesystem>
#include <iterator>
#include <stdexcept>
#include <utility>
#include "JsonFile.h"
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

    State ParseState(const std::string& name)
    {
        for (std::size_t index = 0; index < std::size(kStateNames); ++index)
            if (name == kStateNames[index]) return static_cast<State>(index);
        throw std::runtime_error("Unknown animation state: " + name);
    }

    std::filesystem::path Resolve(const std::string& path)
    {
        std::string resolved, error;
        if (!ResourceManager::ResolvePath(path, resolved, error)) throw std::runtime_error(error);
        return std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
    }

    AnimationTransitionSettings Decode(const nlohmann::json& value)
    {
        AnimationTransitionSettings settings;
        const std::string mode = value.value("startMode", std::string("Immediate"));
        if (mode == "AfterExitTime") settings.StartMode = AnimationTransitionStartMode::AfterExitTime;
        else if (mode == "EarlyExitTime") settings.StartMode = AnimationTransitionStartMode::EarlyExitTime;
        else if (mode != "Immediate") throw std::runtime_error("Invalid transition start mode.");
        const std::string curve = value.value("curve", std::string("Linear"));
        if (curve == "SmoothStep") settings.Curve = Animator::BlendCurve::SmoothStep;
        else if (curve != "Linear") throw std::runtime_error("Invalid blend curve.");
        settings.ExitTimeStart = value.value("exitTimeStart", settings.ExitTimeStart);
        settings.BlendSeconds = value.value("blendSeconds", settings.BlendSeconds);
        settings.TargetStartNormalizedTime = value.value("targetStartNormalizedTime", settings.TargetStartNormalizedTime);
        settings.PreserveCurrentPose = value.value("preserveCurrentPose", settings.PreserveCurrentPose);
        if (!LucianAnimationTransitions::IsValid(settings)) throw std::runtime_error("Invalid transition time values.");
        return settings;
    }
}

bool LucianAnimationTransitions::IsValid(const AnimationTransitionSettings& settings)
{
    const auto normalized = [](float value) { return std::isfinite(value) && value >= 0.0f && value <= 1.0f; };
    return normalized(settings.ExitTimeStart) && normalized(settings.TargetStartNormalizedTime) &&
        std::isfinite(settings.BlendSeconds) && settings.BlendSeconds >= 0.0f &&
        (settings.StartMode == AnimationTransitionStartMode::Immediate || settings.StartMode == AnimationTransitionStartMode::AfterExitTime ||
            settings.StartMode == AnimationTransitionStartMode::EarlyExitTime) &&
        (settings.Curve == Animator::BlendCurve::Linear || settings.Curve == Animator::BlendCurve::SmoothStep);
}

const char* LucianAnimationTransitions::GetStateName(State state)
{
    const auto index = static_cast<std::size_t>(state);
    return (index < std::size(kStateNames)) ? kStateNames[index] : "Unknown";
}

std::optional<AnimationTransitionSettings> LucianAnimationTransitions::Find(State from, State to) const
{
    const auto found = m_Overrides.find({from, to});
    return (found == m_Overrides.end()) ? std::nullopt : std::optional(found->second);
}

bool LucianAnimationTransitions::Set(State from, State to, const AnimationTransitionSettings& settings)
{
    if (static_cast<std::size_t>(from) >= std::size(kStateNames) ||
        static_cast<std::size_t>(to) >= std::size(kStateNames) || from == to || !IsValid(settings)) return false;
    m_Overrides[{from, to}] = settings;
    return true;
}

bool LucianAnimationTransitions::Load(const std::string& path, std::string& error)
{
    error.clear();
    try
    {
        const nlohmann::json document = JsonFile::Load(Resolve(path));
        if (!document.is_object() || document.at("formatVersion") != 1 || !document.at("transitions").is_array())
            throw std::runtime_error("Unsupported animation transition document.");
        LucianAnimationTransitions candidate;
        for (const nlohmann::json& value : document.at("transitions"))
        {
            const State from = ParseState(value.at("from").get<std::string>());
            const State to = ParseState(value.at("to").get<std::string>());
            if (candidate.Find(from, to) || !candidate.Set(from, to, Decode(value)))
                throw std::runtime_error("Duplicate or invalid transition pair.");
        }
        // 全項目が正しい場合だけ反映し、失敗時は設定と原本を保持する。
        m_Overrides = std::move(candidate.m_Overrides);
        return true;
    }
    catch (const std::exception& exception) { error = path + ": " + exception.what(); return false; }
}

#if defined(_DEBUG)
bool LucianAnimationTransitions::Save(const std::string& path, std::string& error) const
{
    error.clear();
    try
    {
        nlohmann::json transitions = nlohmann::json::array();
        for (const auto& [pair, settings] : m_Overrides)
        {
            transitions.push_back({{"from", GetStateName(pair.first)}, {"to", GetStateName(pair.second)},
                {"startMode", (settings.StartMode == AnimationTransitionStartMode::EarlyExitTime) ? "EarlyExitTime" :
                    (settings.StartMode == AnimationTransitionStartMode::AfterExitTime) ? "AfterExitTime" : "Immediate"},
                {"exitTimeStart", settings.ExitTimeStart}, {"blendSeconds", settings.BlendSeconds},
                {"targetStartNormalizedTime", settings.TargetStartNormalizedTime},
                {"curve", (settings.Curve == Animator::BlendCurve::SmoothStep) ? "SmoothStep" : "Linear"},
                {"preserveCurrentPose", settings.PreserveCurrentPose}});
        }
        JsonFile::Save(Resolve(path), {{"formatVersion", 1}, {"transitions", transitions}});
        return true;
    }
    catch (const std::exception& exception) { error = path + ": " + exception.what(); return false; }
}
#endif
