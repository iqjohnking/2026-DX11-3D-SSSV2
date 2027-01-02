#pragma once

/// 攻撃の命中直前に出す十字の攻撃予告の種類。プレイヤーに勧める対処（ジャスト回避・ジャストパリィ）を表す。
enum class AttackWarningType { JustEvade, JustParry };

/// 一つの攻撃が出す攻撃予告。種類と、命中の何秒前から出すか。各敵人の攻撃設定に置く。
struct AttackWarningSettings
{
    AttackWarningType Type = AttackWarningType::JustEvade;
    float Seconds = 0.0f;
};
