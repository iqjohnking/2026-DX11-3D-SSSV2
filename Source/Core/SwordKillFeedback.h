#pragma once

#include <SimpleMath.h>

/// 剣で敵を倒した一撃の演出の設定。assets/settings/sword_kill_feedback.json に保存する。
/// 停止の長さは hit_stop.json の撃破の停止、斬痕と火花は particles.json の SwordKillHit が持つ。
struct SwordKillFeedbackSettings
{
    /// 画面中央へ向かう放射ぼかしの長さ（実時間）と最大の強さ（中心へ寄せる距離の比）。
    float BlurSeconds = 0.0f;
    float BlurStrength = 0.0f;
    /// 振りの向きに沿った鏡頭の揺れ。角度は最大の振れ幅。
    float ShakeDegrees = 0.0f;
    float ShakeSeconds = 0.0f;
    float ShakeCycles = 0.0f;
};

/// 剣で敵を倒した時の放射ぼかしの計時と、振りの向きの鏡頭の揺れの要求。実時間で進め、ヒットストップ中も続ける。
struct SwordKillFeedback
{
    static inline SwordKillFeedbackSettings Settings{};

    /// swingDirection はワールド座標の剣の振りの向き。鏡頭はこの向きを画面へ写した方向に揺れる。
    static void Request(const DirectX::SimpleMath::Vector3& swingDirection);
    /// 暫停中は呼ばない。
    static void Tick(float realDeltaTime);
    static void Clear() { s_ElapsedSeconds = -1.0f; }
    /// 放射ぼかしの今の強さ。0 なら描かない。
    static float GetBlurStrength();

private:
    // 負なら再生していない。
    static inline float s_ElapsedSeconds = -1.0f;
};
