#include "GameScene.h"

#include <memory>
#include <utility>

#include "TestModelObj.h"

bool GameScene::Initialize(std::string& error)
{
    auto model = std::make_unique<TestModelObj>();
    if (!model->Initialize("assets/model/cylinder/cylinder.obj", error))
        return false;
    GetCamera().SetView({3.0f, 2.0f, -4.0f}, {0.0f, 0.5f, 0.0f});
    GetGameObjectCollection().Add(std::move(model));
    return true;
}
