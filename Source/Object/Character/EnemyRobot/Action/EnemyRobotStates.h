#pragma once

/// 行動の状態と、表示するアニメーションを別々に管理する。
enum class EnemyRobotActionState { Idle, Walk, WalkBack, Run, Shoot, ElectricAttack, Damaged, Dead };
enum class EnemyRobotAnimationState { Idle, Walk, WalkBack, Run, Shoot, ElectricDischarge, Damage, Death };
