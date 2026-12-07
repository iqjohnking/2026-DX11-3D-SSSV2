#pragma once

#include <SimpleMath.h>
#include "Collision/AttackSettings.h"

/// 命中時点の攻撃設定と方向を保持する。
struct HitInfo
{
    AttackSettings Attack;
    DirectX::SimpleMath::Vector3 Direction = DirectX::SimpleMath::Vector3::Forward;
};
