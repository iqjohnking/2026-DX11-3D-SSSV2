#pragma once

class GameObjectCollection;

// Lucian が所有する射撃武器。追従、照準、発射間隔と弾の生成を担当する。
// シーン物件や Singleton ではなく、LucianCharacter の構成要素とする。
class LucianDrone final
{
public:
    void Update(float deltaTime);
    // 未実装。発射条件を確認し、生成した DroneProjectile の所有権を集合へ渡す。
    void Fire(GameObjectCollection& objects);
    void Draw();
};
