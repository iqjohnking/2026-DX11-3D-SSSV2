#pragma once

// Lucian が所有する近接武器。刀の外見、取り付け位置と攻撃形状を担当する。
// 攻撃の受付と動作のタイミングは LucianCharacter が決める。
class LucianSword final
{
public:
    void Update(float deltaTime);
    void Attack();
    void Draw();
};
