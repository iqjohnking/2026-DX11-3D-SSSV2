#pragma once

#include "Object/Bullet/BulletManager.h"
#include "Object/Character/EnemyManager.h"

class BulletLibrary;
class ObjectManager;

/// 一つの場面の世界で使う管理者をまとめる。Game が現在の世界を一つ持ち、場面の切り替えで作り直す。
/// 世界のオブジェクトは生成時に管理者を受け取るため、世界はオブジェクトを全て解放してから作り直す。
class World final
{
public:
    World(BulletLibrary& bulletLibrary, ObjectManager& objects) : m_Bullets(bulletLibrary), m_Enemies(objects, m_Bullets) {}
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    BulletManager& GetBullets() { return m_Bullets; }
    EnemyManager& GetEnemies() { return m_Enemies; }

private:
    BulletManager m_Bullets;
    // 敵は弾を参照するため、弾の後に置く。
    EnemyManager m_Enemies;
};
