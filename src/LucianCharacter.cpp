#include "LucianCharacter.h"

LucianCharacter::LucianCharacter(int maxHealth, GameObjectCollection& objects)
    : PlayableCharacterBase(maxHealth), m_Objects(objects)
{
}

void LucianCharacter::Update(float deltaTime)
{
    if (!IsAlive())
        return;

    // 未実装。入力と行動を判断し、移動・アニメーション姿勢を更新する。
    // 必要な位置や骨の姿勢を武器へ渡す処理は、モデル実装時に追加する。
    m_Drone.Update(deltaTime);
    m_Sword.Update(deltaTime);
    // 未実装。刀の攻撃形状を本体の Collider に反映する。
}

void LucianCharacter::Draw()
{
    // 未実装。Lucian 本体のモデルを描画する。
    m_Sword.Draw();
    m_Drone.Draw();
}

void LucianCharacter::FireDrone()
{
    if (IsAlive())
        m_Drone.Fire(m_Objects);
}

void LucianCharacter::AttackWithSword()
{
    if (IsAlive())
        m_Sword.Attack();
}

void LucianCharacter::OnDeath()
{
    // 未実装。操作と攻撃を止め、死亡演出や削除要求を行う。
    // 発射済みの弾はシーンの集合が所有し、Lucian とは独立して更新する。
}
