#pragma once

#include "GameObjectCollection.h"
#include "CollisionSystem.h"
#include "SceneName.h"
#include "Camera.h"
#include "CameraControllerBase.h"
#include "SceneLightingSettings.h"
#include <memory>
#include <string>
#include <utility>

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
    virtual bool UsesMouseLook() const { return false; }
    virtual void Update(float deltaTime) { (void)deltaTime; }
    Camera& GetCamera() { return m_Camera; }
    const Camera& GetCamera() const { return m_Camera; }
    DirectionalLightSettings& GetDirectionalLight() { return m_DirectionalLight; }
    const DirectionalLightSettings& GetDirectionalLight() const { return m_DirectionalLight; }
    ToonSettings& GetToonSettings() { return m_ToonSettings; }
    const ToonSettings& GetToonSettings() const { return m_ToonSettings; }
    CameraControllerBase* GetCameraController() const { return m_CameraController.get(); }
    // 制御の所有権を受け取る。nullptr なら現在の相機を固定する。
    void SetCameraController(std::unique_ptr<CameraControllerBase> controller)
    {
        if (controller)
            controller->ResetFromCamera(m_Camera);
        m_CameraController = std::move(controller);
    }
    GameObjectCollection& GetGameObjectCollection() { return m_GameObjectCollection; }
    const GameObjectCollection& GetGameObjectCollection() const { return m_GameObjectCollection; }
    CollisionSystem& GetCollisionSystem() { return m_CollisionSystem; }

protected:
    SceneBase() : m_CollisionSystem(m_GameObjectCollection) {}

private:
    Camera m_Camera;
    // 場面の設定は場面が持ち、Renderer は描画時の GPU データだけを持つ。
    DirectionalLightSettings m_DirectionalLight;
    ToonSettings m_ToonSettings;
    std::unique_ptr<CameraControllerBase> m_CameraController;
    GameObjectCollection m_GameObjectCollection;
    CollisionSystem m_CollisionSystem;
};

inline SceneBase::~SceneBase() = default;
