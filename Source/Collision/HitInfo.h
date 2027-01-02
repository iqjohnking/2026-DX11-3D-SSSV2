#pragma once

#include <cstdint>
#include <SimpleMath.h>
#include "Collision/AttackSettings.h"

/// 命中時点の攻撃設定と方向を保持する。
struct HitInfo
{
    AttackSettings Attack;
    DirectX::SimpleMath::Vector3 Direction = DirectX::SimpleMath::Vector3::Forward;
    /// 攻撃したキャラクター。弾は撃った側。0 は攻撃者のいない被弾で、ガードできない。
    std::uint64_t AttackerId = 0;
};
