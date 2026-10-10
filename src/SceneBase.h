#pragma once

#include "GameObjectCollection.h"
#include "CollisionSystem.h"
#include "SceneName.h"
#include "Camera.h"
#include <string>

// 物件と衝突管理の寿命は、それらが所属する SceneBase と一致する。
// 場面固有のルールと物件を持ち、更新・描画の呼び出し順は Game が管理する。
class SceneBase
{
public:
    virtual ~SceneBase() = 0;
    SceneBase(const SceneBase&) = delete;
    SceneBase& operator=(const SceneBase&) = delete;

    virtual SceneName GetName() const = 0;
    virtual bool Initialize(std::string& error) { error.clear(); return true; }
    virtual void Update(float deltaTime) { (void)deltaTime; }
    Camera& GetCamera() { return m_Camera; }
    const Camera& GetCamera() const { return m_Camera; }
    GameObjectCollection& GetGameObjectCollection() { return m_GameObjectCollection; }
    CollisionSystem& GetCollisionSystem() { return m_CollisionSystem; }

protected:
    SceneBase() : m_CollisionSystem(m_GameObjectCollection) {}

private:
    Camera m_Camera;
    GameObjectCollection m_GameObjectCollection;
    CollisionSystem m_CollisionSystem;
};

inline SceneBase::~SceneBase() = default;
