#include "GameScene.h"

#include <memory>
#include <utility>

#include "StageGround.h"
#include "StagePlatform.h"
#include "StageRamp.h"
#include "StageCylinder.h"

using namespace DirectX::SimpleMath;

bool GameScene::Initialize(std::string& error)
{
    // 場面は配置だけを決める。メッシュ・Shader・Collider の準備は地形自身が行う。
    const auto addTerrain = [&](std::unique_ptr<StageTerrainBase> terrain, const Vector3& position, float yaw = 0.0f)
    {
        terrain->GetTransform().SetPosition(position);
        terrain->GetTransform().SetRotation({0.0f, yaw, 0.0f});
        if (!terrain->Initialize(error))
            return false;
        GetGameObjectCollection().Add(std::move(terrain));
        return true;
    };
    // 平地、段差、平頂の斜面、回転した斜面、円形の足場を比較できる配置。
    if (!addTerrain(std::make_unique<StageGround>(32.0f, 28.0f), {0.0f, 0.0f, 0.0f}) ||
        !addTerrain(std::make_unique<StagePlatform>(4.0f, 0.5f, 4.0f), {-6.0f, 0.25f, -2.0f}) ||
        !addTerrain(std::make_unique<StagePlatform>(4.0f, 1.5f, 4.0f), {-6.0f, 0.75f, 3.0f}) ||
        !addTerrain(std::make_unique<StagePlatform>(4.0f, 3.0f, 4.0f), {-6.0f, 1.5f, 8.0f}) ||
        !addTerrain(std::make_unique<StageRamp>(3.0f, 2.0f, 6.0f, 2.0f, 1.0f), {0.0f, 0.0f, 2.0f}) ||
        !addTerrain(std::make_unique<StageRamp>(3.0f, 1.5f, 5.0f, 1.0f, 1.0f), {6.0f, 0.0f, 3.0f}, DirectX::XM_PIDIV2) ||
        !addTerrain(std::make_unique<StageCylinder>(1.5f, 2.0f), {3.0f, 1.0f, -5.0f}) ||
        !addTerrain(std::make_unique<StageCylinder>(2.0f, 4.0f), {8.0f, 2.0f, 8.0f}))
        return false;
    GetCamera().SetView({30.0f, 28.0f, -36.0f}, {0.0f, 0.8f, 2.0f});
    return true;
}
