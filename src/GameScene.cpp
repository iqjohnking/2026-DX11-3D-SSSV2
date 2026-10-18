#include "GameScene.h"

#include <memory>
#include <utility>

#include "StageGround.h"
#include "StagePlatform.h"
#include "StageRamp.h"
#include "StageCylinder.h"
#include "LucianCharacter.h"
#include "EnemyRobot.h"
#include "PlayerGroundIndicator.h"
#include "Game.h"
#include "ObjectManager.h"
#include "CameraManager.h"
#include "RenderingSettings.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kGameplayFovDegrees = 50.0f;
}

bool GameScene::Initialize(Game& game, std::string& error)
{
    auto& objects = game.GetObjectManager();
    auto& collision = game.GetCollisionSystem();
    // 場面は配置だけを決める。メッシュ・Shader・Collider の準備は地形自身が行う。
    const auto addTerrain = [&](std::shared_ptr<StageTerrainBase> terrain, const Vector3& position, float yaw = 0.0f)
    {
        terrain->GetTransform().SetPosition(position);
        terrain->GetTransform().SetRotation({0.0f, yaw, 0.0f});
        if (!terrain->Initialize(error))
            return false;
        objects.Add(terrain);
        return true;
    };
    // 平地、段差、平頂の斜面、回転した斜面、円形の足場を比較できる配置。
    // 配置では斜面を50度未満、壁を70度超にし、50～70度の紛らわしい傾斜を避ける。
    // 角度は Scale 適用後の高さと斜面の水平長で確認する。形状自体に角度制限は設けない。
    if (!addTerrain(std::make_shared<StageGround>(32.0f, 28.0f), {0.0f, 0.0f, 0.0f}) ||
        !addTerrain(std::make_shared<StagePlatform>(4.0f, 0.5f, 4.0f), {-6.0f, 0.25f, -2.0f}) ||
        !addTerrain(std::make_shared<StagePlatform>(4.0f, 1.5f, 4.0f), {-6.0f, 0.75f, 3.0f}) ||
        !addTerrain(std::make_shared<StagePlatform>(4.0f, 3.0f, 4.0f), {-6.0f, 1.5f, 8.0f}) ||
        !addTerrain(std::make_shared<StageRamp>(3.0f, 2.0f, 6.0f, 2.0f, 1.0f), {0.0f, 0.0f, 2.0f}) ||
        !addTerrain(std::make_shared<StageRamp>(3.0f, 1.5f, 5.0f, 1.0f, 1.0f), {6.0f, 0.0f, 3.0f}, DirectX::XM_PIDIV2) ||
        !addTerrain(std::make_shared<StageCylinder>(1.5f, 2.0f), {3.0f, 1.0f, -5.0f}) ||
        !addTerrain(std::make_shared<StageCylinder>(2.0f, 4.0f), {8.0f, 2.0f, 8.0f}))
        return false;
    auto character = std::make_shared<LucianCharacter>(100, objects, collision);
    character->GetTransform().SetPosition({0.0f, 0.0f, -3.0f});
    // V1 test3d.json の Lucian と同じ等倍、630 度の Y 回転。
    character->GetTransform().SetRotation({0.0f, DirectX::XMConvertToRadians(630.0f), 0.0f});
    if (!character->Initialize(error)) return false;
    std::string settingsMessage;
    if (!RenderingSettings::LoadLucianSettings(GetName(), *character, settingsMessage))
        OutputDebugStringA((settingsMessage + "\n").c_str());
    objects.Add(character);
    auto enemy = std::make_shared<EnemyRobot>(objects, collision, character, game.GetParticleManager());
    enemy->GetTransform().SetPosition({4.0f, 0.0f, 2.0f});
    if (!enemy->Initialize(error)) return false;
    objects.Add(enemy);
    auto groundIndicator = std::make_shared<PlayerGroundIndicator>(character, collision);
    if (!groundIndicator->Initialize(error)) return false;
    objects.Add(groundIndicator);
    auto cameras = CameraManager::GetInstance();
    cameras->GetCamera().SetView({4.0f, 2.3f, -7.0f}, {0.0f, 0.9f, -3.0f});
    cameras->GetCamera().SetPerspective(DirectX::XMConvertToRadians(kGameplayFovDegrees), 0.1f, 1000.0f);
    cameras->ConfigureGameplay(objects, collision, character);
    return true;
}
