#pragma once

#include <map>
#include <optional>
#include <string>
#include "Animator.h"
#include "LucianAnimationSettings.h"

enum class AnimationTransitionStartMode { Immediate, AfterExitTime, EarlyExitTime };

// 動作の許可とは分離した、アニメーション A → B の表示設定。
struct AnimationTransitionSettings
{
    AnimationTransitionStartMode StartMode = AnimationTransitionStartMode::Immediate;
    float ExitTimeStart = 0.0f;
    float BlendSeconds = 0.15f;
    float TargetStartNormalizedTime = 0.0f;
    Animator::BlendCurve Curve = Animator::BlendCurve::Linear;
    bool PreserveCurrentPose = false;
};

// 編集した組み合わせだけを保持する。未設定の組み合わせは動作側の既定値を使う。
class LucianAnimationTransitions final
{
public:
    using State = LucianAnimationState;
    static constexpr const char* kDefaultPath = "assets/anim/lucian_animation_transitions.json";
    std::optional<AnimationTransitionSettings> Find(State from, State to) const;
    bool Set(State from, State to, const AnimationTransitionSettings& settings);
    void Reset(State from, State to) { m_Overrides.erase({from, to}); }
    void ResetAll() { m_Overrides.clear(); }
    bool Load(const std::string& path, std::string& error);
    bool Save(const std::string& path, std::string& error) const;
    static bool IsValid(const AnimationTransitionSettings& settings);
    static const char* GetStateName(State state);

private:
    std::map<std::pair<State, State>, AnimationTransitionSettings> m_Overrides;
};
