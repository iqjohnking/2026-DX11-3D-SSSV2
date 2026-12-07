/// @file

#pragma once

/// 攻撃が近接か遠隔かを表す。
enum class AttackType { Melee, Ranged };
/// 被弾時の反応の強さ。
enum class HitStrength { None, Light, Medium, Heavy };

/// 攻撃の調整値は攻撃側の設定ファイルに置く。既定値は被弾反応のない中性値。
struct AttackSettings
{
    int Damage = 0;
    AttackType Type = AttackType::Melee;
    HitStrength Strength = HitStrength::None;
    float KnockbackSpeed = 0.0f;   // 水平方向の初速。
    float LaunchSpeed = 0.0f;      // Heavy の上向き初速。0 なら水平だけ。
    float KnockbackSeconds = 0.0f;
    float ShakeDistance = 0.0f;    // Light のモデルだけの揺れ幅。
    float ShakeSeconds = 0.0f;
    float HitStopSeconds = 0.0f;   // 命中時の時間停止。0 なら強度ごとの共通値（hit_stop.json）。
    bool IsValid() const;
};
