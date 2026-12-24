#pragma once

#include <algorithm>
#include <optional>

class CutsceneSystem;

/// 演出を飛ばす操作の長押し時間と、前後の暗転に使う時間。
struct CutsceneSkipSettings
{
    float HoldSeconds = 0.0f;
    float FadeOutSeconds = 0.0f;
    float BlackSeconds = 0.0f;
    float FadeInSeconds = 0.0f;
};

/// 長押しで演出を飛ばす。押している時間を数え、画面を暗くしてから CutsceneSystem に飛ばさせ、明けるまで進める。
/// 画面には描かず、提示と暗転の進み具合だけを持つ。描くのは CutsceneSkipUI。
class CutsceneSkipController final
{
public:
    /// 実時間で進め、このフレームで演出を飛ばしたら true。
    bool Update(CutsceneSystem& cutscenes, const CutsceneSkipSettings& settings, float realDeltaTime);
    /// 演出中でない間に呼び、長押しと提示を消す。暗転は明けるまで続ける。
    void ResetInput();

    /// 暗くなり始めてから明け切るまで true。この間は遊びもリザルト操作も進めない。
    bool IsFading() const { return m_Fade != Fade::None; }
    /// 画面を覆う黒の濃さ（0〜1）。場面切り替えと同じく、頭と尾をゆっくりにする。
    float GetFadeAlpha() const { return m_FadeProgress * m_FadeProgress * (3.0f - 2.0f * m_FadeProgress); }
    /// 長押しの進み具合（0〜1）。
    float GetHoldProgress(const CutsceneSkipSettings& settings) const { return std::min(1.0f, m_HoldSeconds / settings.HoldSeconds); }
    /// 最後の入力からの秒数。提示はこの間だけ出し、その後で消える。まだ何も押していなければ空。
    std::optional<float> GetPromptElapsed() const { return m_IsPromptShown ? std::optional(m_PromptElapsed) : std::nullopt; }
    /// 飛ばせない演出でスキップを押してからの秒数。押していなければ空。
    std::optional<float> GetDeniedElapsed() const { return m_DeniedElapsed; }

private:
    enum class Fade { None, Out, Black, In };

    // 暗転を進める。暗くなり切った時に演出を飛ばし、飛ばせたら true。
    bool UpdateFade(CutsceneSystem& cutscenes, const CutsceneSkipSettings& settings, float realDeltaTime);
    // 提示と長押しを進め、押し切ったら暗転を始める。
    void UpdateHold(const CutsceneSystem& cutscenes, const CutsceneSkipSettings& settings, float realDeltaTime);

    Fade m_Fade = Fade::None;
    float m_FadeProgress = 0.0f;
    float m_BlackSeconds = 0.0f;
    // 演出の前から押していた確認入力は、いったん放すまで長押しに数えない。
    bool m_IsInputArmed = false;
    float m_HoldSeconds = 0.0f;
    float m_PromptElapsed = 0.0f;
    bool m_IsPromptShown = false;
    std::optional<float> m_DeniedElapsed;
};
