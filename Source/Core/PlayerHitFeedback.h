#pragma once

#include <SimpleMath.h>
#include "Collision/AttackSettings.h"
#include "Graphics/Passes/PostProcess/ScreenGlitchPass.h"

/// 主役の被弾の反応と、倒れた時の停止の設定。assets/settings/player_hit_feedback.json に保存する。
struct PlayerHitFeedbackSettings
{
    /// 中・重の被弾後に受撃判定を閉じる秒数。
    float InvincibleSeconds = 0.0f;
    /// 画面の乱れと HUD の揺れの長さ。受撃音（GetHit_Noise01）の長さにそろえる。
    float EffectSeconds = 0.0f;
    /// 上下の錯開の最大量（画面に対する比）。
    float TearStrength = 0.0f;
    /// 色の分離の最大量（画面の幅に対する比）。
    float RgbSplit = 0.0f;
    /// 中・重と軽の HUD の揺れの最大量（高さ 1080 換算のピクセル）。
    float HudShakePixels = 0.0f;
    float LightHudShakePixels = 0.0f;
    /// 倒れた一撃の後、死亡演出の前に世界を止める秒数。この間に鏡頭を引きながら視野を狭める。
    float DeathStopSeconds = 0.0f;
    /// 停止の終わりの視野角の倍率（1 未満で狭める）。
    float DeathFieldOfViewScale = 1.0f;
};

/// 主役の被弾で出す画面の乱れと HUD の揺れの計時。実時間で進め、ヒットストップや減速の影響を受けない。
/// 中・重は乱れと揺れ、軽は小さな揺れだけ、None は何もしない。描画側は Get* で量だけを読む。
struct PlayerHitFeedback
{
    static inline PlayerHitFeedbackSettings Settings{};

    static void Request(HitStrength strength);
    /// 暫停中は呼ばない。
    static void Tick(float realDeltaTime);
    static void Clear() { s_ElapsedSeconds = -1.0f; }
    static ScreenGlitchParameters GetGlitch();
    /// 高さ 1080 換算のピクセル。描画側が画面の高さに合わせて拡縮する。
    static DirectX::SimpleMath::Vector2 GetHudOffset();

private:
    // 負なら再生していない。
    static inline float s_ElapsedSeconds = -1.0f;
    static inline bool s_IsGlitch = false;
};
