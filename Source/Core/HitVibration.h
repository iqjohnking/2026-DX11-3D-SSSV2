#pragma once

#include "Collision/AttackSettings.h"
#include "Object/Character/CharacterFaction.h"

/// 命中時のゲームパッドの振動の設定。assets/settings/hit_vibration.json に保存する。
struct HitVibrationSettings
{
    /// 振動一回分。強さは 0～1、Seconds の間は一定の強さで鳴らす。
    struct Profile
    {
        /// 重く響く側のモーター。
        float LowFrequency = 0.0f;
        /// 細かく速い側のモーター。
        float HighFrequency = 0.0f;
        float Seconds = 0.0f;
    };

    /// 攻撃の強さごとの振動。Light は主役が軽い攻撃を受けた時にも使う。
    Profile Light;
    Profile Medium;
    Profile Heavy;
    /// 敵を倒した一撃。攻撃の強さによらない。
    Profile Kill;
    /// 主役が中・重の攻撃を受けた時。
    Profile PlayerHit;
};

/// 命中の振動の計時。実時間で進め、ヒットストップ中も続ける。
/// 命中を知らせる側は Request だけを呼び、装置への出力は Game が行う。
struct HitVibration
{
    static inline HitVibrationSettings Settings{};

    /// 強さが None の命中（子機の通常弾など）は、敵を倒した時だけ振動する。強い振動の途中で弱い振動へ格下げしない。
    static void Request(CharacterFaction victim, HitStrength strength, bool isKill);
    /// 暫停中は呼ばない。
    static void Tick(float realDeltaTime);
    static void Clear() { s_Current = {}; }
    static float GetLowFrequency() { return s_Current.LowFrequency; }
    static float GetHighFrequency() { return s_Current.HighFrequency; }

private:
    // 再生中の振動。Seconds は残り時間で、尽きたら全て 0 に戻す。
    static inline HitVibrationSettings::Profile s_Current{};
};
