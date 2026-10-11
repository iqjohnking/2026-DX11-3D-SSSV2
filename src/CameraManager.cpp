#include "CameraManager.h"

#include "SceneManager.h"

std::shared_ptr<CameraManager> CameraManager::GetInstance()
{
    static std::shared_ptr<CameraManager> instance(new CameraManager());
    return instance;
}

Camera* CameraManager::GetCurrentCamera() const
{
    SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene();
    return scene ? &scene->GetCamera() : nullptr;
}

void CameraManager::Update(float deltaTime)
{
    if (SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene())
    {
        if (CameraControllerBase* controller = scene->GetCameraController())
            controller->Update(scene->GetCamera(), deltaTime);
    }
}
