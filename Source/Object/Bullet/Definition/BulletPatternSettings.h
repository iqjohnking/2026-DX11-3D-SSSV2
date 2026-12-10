#pragma once

#include <string>

/// 二波目以降の向き。EachWave は毎波標的へ向き直し、LockAtStart は一波目の向きを最後まで使う。
enum class BulletPatternAim { EachWave, LockAtStart };

/// 一回の攻撃で撃つ弾の並びと数。一波ごとに射撃動作を一回行い、動作の "Shoot" 通知で一波を撃つ。
/// 調整値は assets/settings/bullet_patterns.json の defaults と各パターンの差分に置く。
struct BulletPatternSettings
{
    std::string Name;
    /// 一波の弾数と、それを並べる水平の角度幅。中央は射手の正面。
    int Count = 1;
    float SpreadDegrees = 0.0f;
    /// 射撃動作の回数。被弾などで動作が中断されると、残りの波は撃たない。
    int Waves = 1;
    BulletPatternAim Aim = BulletPatternAim::EachWave;
    /// 波の間隔（秒）。この範囲で毎回選び、射撃動作の通知を使わずに撃つ。両方 0 なら通知で撃つ。
    float IntervalMinSeconds = 0.0f;
    float IntervalMaxSeconds = 0.0f;
    float BulletSpeed = 0.0f;
    float BulletLifetimeSeconds = 0.0f;
    float BulletRadius = 0.0f;
    /// 弾の外見。assets/settings/bullet_styles.json の種類名と、色に掛ける倍率。
    std::string BulletStyle;
    float BulletIntensity = 1.0f;
};
