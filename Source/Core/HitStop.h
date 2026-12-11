#pragma once

#include <algorithm>
#include "Collision/AttackSettings.h"
#include "Object/Character/CharacterFaction.h"

/// 命中時の短い時間停止の設定。assets/settings/hit_stop.json に保存する。
struct HitStopSettings
{
    float LightHitStopSeconds = 0.0f;
    float MediumHitStopSeconds = 0.0f;
    float HeavyHitStopSeconds = 0.0f;
    /// 敵を倒した一撃の停止時間。攻撃の種類によらず、通常の停止より短くはしない。
    float KillHitStopSeconds = 0.0f;
    /// 敵が被弾した時にヒットストップを受け付ける。
    bool IsEnemyHitEnabled = false;
    /// 味方が被弾した時にヒットストップを受け付ける。
    bool IsPlayerHitEnabled = false;
};

/// 世界の更新だけに掛け、カメラと UI は実時間のまま。
/// 命中を知らせる側は Request だけを呼び、停止の適用は Game が行う。
struct HitStop
{
    static inline HitStopSettings Settings{};

    /// 被弾側の所属に対応する設定が有効で、被弾反応の強さが None 以外（または敵の撃破）なら停止を予約する。
    /// HitStopSeconds が正ならその値、そうでなければ強さ別の共通値を使う。現在の残り時間より短くはしない。
    /// isKill はこの命中で被弾側が倒れた場合。敵なら強さによらず撃破の停止時間まで伸ばす。
    static void Request(CharacterFaction victim, const AttackSettings& attack, bool isKill)
    {
        const bool isEnemy = victim == CharacterFaction::Enemy;
        const bool isEnabled = (isEnemy && Settings.IsEnemyHitEnabled) ||
            (victim == CharacterFaction::Ally && Settings.IsPlayerHitEnabled);
        if (!isEnabled) return;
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
        if (attack.Strength == HitStrength::None) seconds = 0.0f;
        if (isKill && isEnemy) seconds = std::max(seconds, Settings.KillHitStopSeconds);
        s_Remaining = std::max(s_Remaining, seconds);
    }
    /// 設定によらず、少なくとも seconds の間だけ世界を止める。主役が倒れた後の停止に使う。
    static void Hold(float seconds) { s_Remaining = std::max(s_Remaining, seconds); }
    static bool IsActive() { return s_Remaining > 0.0f; }
    /// 実時間の秒数だけ残り時間を減らす。停止中も Game が呼ぶ。
    static void Tick(float realDeltaTime) { s_Remaining = std::max(0.0f, s_Remaining - realDeltaTime); }
    static void Clear() { s_Remaining = 0.0f; }

private:
    static inline float s_Remaining = 0.0f;
};
