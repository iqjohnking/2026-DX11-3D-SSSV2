/// @file

#pragma once

/// 攻撃が近接か遠隔かを表す。
enum class AttackType { Melee, Ranged };
/// 攻撃の衝撃力。受けた側の重さ（CharacterWeight）と比べて、被弾の状態を決める。
enum class HitStrength { None, Light, Medium, Heavy };

/// 攻撃の調整値は攻撃側の設定ファイルに置く。既定値は被弾反応のない中性値。
struct AttackSettings
{
    int Damage = 0;
    AttackType Type = AttackType::Melee;
    HitStrength Strength = HitStrength::None;
    float KnockbackSpeed = 0.0f;   // 水平方向の初速。0 なら動かず、モデルだけが揺れる。
    float LaunchSpeed = 0.0f;      // 撃ち飛ばした時の上向き初速。0 なら水平だけ。
    float KnockbackSeconds = 0.0f;
    float AirPopUpHeight = 0.0f;   // 空中の相手を跳ね上げる高さ。0 なら跳ね上げない。
    float AirPopUpSeconds = 0.0f;  // 跳ね上げてから元の高さへ戻るまでの秒数。
    float AirSlamSpeed = 0.0f;     // 空中の相手を真下へ叩き落とす速さ。0 なら叩き落とさない。
    float ShakeDistance = 0.0f;    // 動かない攻撃を受けたモデルの揺れ幅。
    float ShakeSeconds = 0.0f;
    float HitStopSeconds = 0.0f;   // 命中時の時間停止。0 なら強度ごとの共通値（hit_stop.json）。
    bool IsValid() const;
};
