#pragma once

#include <algorithm>
#include "Collision/AttackSettings.h"
#include "Object/Character/CharacterFaction.h"

// 命中時の短い時間停止の設定。assets/settings/hit_stop.json に保存する。
struct HitStopSettings
{
    float LightHitStopSeconds = 0.0f;
    float MediumHitStopSeconds = 0.0f;
    float HeavyHitStopSeconds = 0.0f;
    // 主役の攻撃が敵に当たった時に止める。
    bool IsEnemyHitEnabled = false;
    // 主役が被弾した時にも止める。
    bool IsPlayerHitEnabled = false;
};

// 世界の更新だけに掛け、カメラと UI は実時間のまま。
// 命中を知らせる側は Request だけを呼び、停止の適用は Game が行う。
struct HitStop
{
    static inline HitStopSettings Settings{};

    // 被弾した側の所属で、主役の攻撃か主役の被弾かを区別する。
    // 攻撃が自身の停止時間（HitStopSeconds）を持てばそれを、なければ強度ごとの共通値を使う。
    static void Request(CharacterFaction victim, const AttackSettings& attack)
    {
        const bool isEnabled = (victim == CharacterFaction::Enemy && Settings.IsEnemyHitEnabled) ||
            (victim == CharacterFaction::Ally && Settings.IsPlayerHitEnabled);
        if (!isEnabled || attack.Strength == HitStrength::None) return;
        float seconds = attack.HitStopSeconds;
        if (seconds <= 0.0f)
        {
            switch (attack.Strength)
            {
            case HitStrength::Light: seconds = Settings.LightHitStopSeconds; break;
            case HitStrength::Medium: seconds = Settings.MediumHitStopSeconds; break;
            case HitStrength::Heavy: seconds = Settings.HeavyHitStopSeconds; break;
            case HitStrength::None: break;
            }
        }
        s_Remaining = std::max(s_Remaining, seconds);
    }
    static bool IsActive() { return s_Remaining > 0.0f; }
    static void Tick(float realDeltaTime) { s_Remaining = std::max(0.0f, s_Remaining - realDeltaTime); }
    static void Clear() { s_Remaining = 0.0f; }

private:
    static inline float s_Remaining = 0.0f;
};
