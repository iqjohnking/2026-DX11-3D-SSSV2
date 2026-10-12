#include "GameScene.h"

#include <memory>
#include <utility>

#include "StageGround.h"
#include "StagePlatform.h"
#include "StageRamp.h"
#include "StageCylinder.h"
#include "FreeCameraController.h"
#include "LucianCharacter.h"
#include "GameplayCameraController.h"
#include "InputActions.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kGameplayFovDegrees = 50.0f;
}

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
    auto character = std::make_unique<LucianCharacter>(100, GetGameObjectCollection(), GetCollisionSystem());
    character->GetTransform().SetPosition({0.0f, 0.0f, -3.0f});
    // V1 test3d.json の Lucian と同じ等倍、630 度の Y 回転。
    character->GetTransform().SetRotation({0.0f, DirectX::XMConvertToRadians(630.0f), 0.0f});
    if (!character->Initialize(error)) return false;
    m_PlayerId = character->GetId();
    GetGameObjectCollection().Add(std::move(character));
    GetCamera().SetView({4.0f, 2.3f, -7.0f}, {0.0f, 0.9f, -3.0f});
    GetCamera().SetPerspective(DirectX::XMConvertToRadians(kGameplayFovDegrees), 0.1f, 1000.0f);
    SelectCameraController();
    return true;
}

void GameScene::SelectCameraController()
{
    if (auto* gameplay = dynamic_cast<GameplayCameraController*>(GetCameraController()))
    {
        m_GameplayCameraSettings = gameplay->GetSettings();
        m_CameraArmSettings = gameplay->GetArm().GetSettings();
    }
    else if (auto* free = dynamic_cast<FreeCameraController*>(GetCameraController()))
        m_FreeCameraSettings = free->GetSettings();

    if (m_FreeCameraMode)
    {
        auto controller = std::make_unique<FreeCameraController>();
        controller->SetSettings(m_FreeCameraSettings);
        SetCameraController(std::move(controller));
    }
    else
    {
        auto controller = std::make_unique<GameplayCameraController>(
            GetGameObjectCollection(), GetCollisionSystem(), m_PlayerId);
        controller->SetSettings(m_GameplayCameraSettings);
        controller->GetArm().SetSettings(m_CameraArmSettings);
        SetCameraController(std::move(controller));
    }
}

void GameScene::Update(float deltaTime)
{
    (void)deltaTime;
    if (InputActions::GetInstance()->IsPressed(InputAction::ToggleCameraMode))
    {
        m_FreeCameraMode = !m_FreeCameraMode;
        SelectCameraController();
    }
    // 同じ WASD を自由相機とキャラクターの両方が消費しない。落下の物理は止めない。
    if (auto* player = dynamic_cast<PlayableCharacterBase*>(GetGameObjectCollection().FindObject(m_PlayerId)))
        player->SetInputEnabled(!m_FreeCameraMode);
}
