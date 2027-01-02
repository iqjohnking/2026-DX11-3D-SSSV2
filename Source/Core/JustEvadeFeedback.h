#pragma once

#include <SimpleMath.h>

#include "Graphics/Passes/PostProcess/RipplePass.h"

class Camera;

/// ジャスト回避の画面演出の設定。assets/settings/just_evade_feedback.json に保存する。スローの長さと速さは lucian.json の justEvade が持つ。
struct JustEvadeFeedbackSettings
{
    /// スロー中の放射ぼかし：入りと戻りの秒数（実時間）と強さ（中心へ寄せる距離の比）。
    float BlurFadeSeconds = 0.0f;
    float BlurStrength = 0.0f;
    /// 成功の瞬間に主役から広がる波紋：秒数（実時間）、最後の半径と帯の幅（画面の高さの比）、押し広げる量。
    float RippleSeconds = 0.0f;
    float RippleRadius = 0.0f;
    float RippleWidth = 0.0f;
    float RippleStrength = 0.0f;
    // 通常攻撃で反撃する時の演出。時間はすべて実時間。
    float WarpHitStopSeconds = 0.0f;
    float CounterBlurOutSeconds = 0.0f;
};

/// ジャスト回避の成功時の波紋と、スロー中の放射ぼかしを実時間で進める。
struct JustEvadeFeedback
{
    static inline JustEvadeFeedbackSettings Settings{};

    /// worldPosition は波紋の中心にする主役の位置。
    static void Request(const DirectX::SimpleMath::Vector3& worldPosition);
    /// 暫停中は呼ばない。isSlowMotion の間はぼかしへ寄せ、終われば戻す。
    static void Tick(float realDeltaTime, bool isSlowMotion);
    static void Clear();
    static float GetBlurStrength();
    static RippleParameters GetRipple(const Camera& camera, float width, float height);

private:
    static inline DirectX::SimpleMath::Vector3 s_Position{};
    // 負なら波紋を出していない。
    static inline float s_RippleElapsedSeconds = -1.0f;
    static inline float s_BlurAmount = 0.0f;
};
