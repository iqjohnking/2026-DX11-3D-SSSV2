#pragma once

/// 攻撃の命中直前に出す十字の予告の種類。プレイヤーに勧める対処（精密回避・弾き）を表す。
enum class CounterWarningType { JustEvade, JustParry };

/// 一つの攻撃が出す予告。種類と、命中の何秒前から出すか。各敵人の攻撃設定に置く。
struct CounterWarningSettings
{
    CounterWarningType Type = CounterWarningType::JustEvade;
    float Seconds = 0.0f;
};
