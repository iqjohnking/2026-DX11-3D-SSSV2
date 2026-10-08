#pragma once

#include "GameObjectCollection.h"
#include "CollisionSystem.h"
#include "SceneName.h"

// 物件と衝突管理の寿命は、それらが所属する SceneBase と一致する。
class SceneBase
{
public:
    virtual ~SceneBase() = 0;
    SceneBase(const SceneBase&) = delete;
    SceneBase& operator=(const SceneBase&) = delete;

    virtual SceneName GetName() const = 0;
    virtual void Update(float deltaTime) { (void)deltaTime; }
    virtual void Draw() {}
    GameObjectCollection& GetGameObjectCollection() { return m_GameObjectCollection; }
    CollisionSystem& GetCollisionSystem() { return m_CollisionSystem; }

protected:
    SceneBase() : m_CollisionSystem(m_GameObjectCollection) {}

private:
    GameObjectCollection m_GameObjectCollection;
    CollisionSystem m_CollisionSystem;
};

inline SceneBase::~SceneBase() = default;
