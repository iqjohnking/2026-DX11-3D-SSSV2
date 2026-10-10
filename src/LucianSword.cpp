#include "LucianSword.h"

void LucianSword::Update(float deltaTime)
{
    (void)deltaTime;
    // 未実装。Lucian から受け取った骨の姿勢に合わせ、手持ち・収納位置を更新する。
}

void LucianSword::Attack()
{
    // 未実装。Lucian が指示した攻撃に必要な刀側の処理を行う。
    // 攻撃形状は Lucian の Collider に反映し、CollisionSystem が判定する。
    // ダメージと同じ攻撃の重複命中は Lucian の衝突通知で処理する。
}

void LucianSword::Draw()
{
    // 未実装。刀のモデルを取り付け位置に描画する。
}
