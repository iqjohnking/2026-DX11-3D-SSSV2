#include "LucianDrone.h"

void LucianDrone::Update(float deltaTime)
{
    (void)deltaTime;
    // 未実装。Lucian から受け取った姿勢に追従し、発射間隔を更新する。
    // 入力の判断は LucianCharacter が行う。
}

void LucianDrone::Fire(GameObjectCollection& objects)
{
    (void)objects;
    // 未実装。発射位置・方向・速度を設定した DroneProjectile を生成する。
    // std::make_unique で生成し、objects.Add へ所有権を渡す。
    // 発射後の移動、命中、寿命は弾側に任せ、発射済みの弾の一覧は持たない。
}

void LucianDrone::Draw()
{
    // 未実装。保持するモデルと追従位置を使い、Drone を描画する。
}
