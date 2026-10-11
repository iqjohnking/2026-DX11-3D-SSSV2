#include <Windows.h>
#include <GameInput.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <SimpleMath.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>
#include <span>
#include <string>
#include <iostream>
#include <cstdlib>
#include <cmath>
#include <unordered_map>

#define private public
#include "Renderer.h"
#include "InputManager.h"
#include "SceneManager.h"
#include "GameObjectCollection.h"
#undef private
#include "GameScene.h"
#include "LucianCharacter.h"
#include "InputActions.h"
#include "CameraManager.h"
#include "GameplayCameraController.h"
#include "FreeCameraController.h"
#include "ResourceManager.h"

// ウィンドウ・入力装置を使わず、実際の場面・モデル・更新経路を検査する。
#include "../src/Renderer.cpp"
#include "../src/InputManager.cpp"
#include "../src/GameObjectCollection.cpp"

HRESULT WINAPI GameInput::v3::GameInputInitialize(REFIID, LPVOID* result)
{
    *result = nullptr;
    return E_NOTIMPL;
}

using namespace DirectX::SimpleMath;
using State = LucianAnimationController::State;

void Check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

int main()
{
    const auto renderer = Renderer::GetInstance();
    Check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, renderer->m_Device.GetAddressOf(), nullptr, renderer->m_Context.GetAddressOf())), "WARP device");
    Check(SUCCEEDED(renderer->Create3DResources()), "WARP scene buffers");
    const auto manager = SceneManager::GetInstance();
    auto scene = std::make_unique<GameScene>();
    GameScene* sceneView = scene.get();
    std::string error;
    Check(scene->Initialize(error), error.c_str());
    manager->m_CurrentScene = std::move(scene);
    auto& objects = sceneView->GetGameObjectCollection();
    objects.BeginFrame();
    LucianCharacter* player = nullptr;
    for (const auto& object : objects.GetObjects())
        if (auto* character = dynamic_cast<LucianCharacter*>(object.get())) player = character;
    Check(player != nullptr, "actual Lucian created");
    const auto hardware = InputManager::GetInstance();
    hardware->m_Active = true;
    hardware->m_TransitionsResetThisFrame = false;
    const auto actions = InputActions::GetInstance();
    const auto frame = [&]()
    {
        objects.BeginFrame();
        actions->Update(*hardware);
        sceneView->Update(1.0f / 60.0f);
        objects.Update(1.0f / 60.0f);
        sceneView->GetCollisionSystem().Update();
        objects.EndFrame();
        CameraManager::GetInstance()->Update(1.0f / 60.0f);
        hardware->m_PreviousKeys = hardware->m_Keys;
    };
    frame();
    Check(player->GetMovement().IsGrounded() && std::abs(player->GetTransform().GetPosition().y) < 0.001f,
        "actual Lucian grounded at spawn");
    Check(player->GetAnimationController().GetState() == State::Idle, "spawn stays Idle without a false landing event");
    const auto& capsule = player->GetMovement().GetCapsule();
    Check(std::isfinite(capsule.Radius) && capsule.Radius > 0.0f && capsule.Radius < 3.0f,
        "actual model bounds form finite capsule");
    std::cout << "Actual capsule radius=" << capsule.Radius << " segment="
        << (capsule.EndPoint - capsule.StartPoint).Length() << '\n';

    auto previous = player->GetTransform().GetPosition();
    hardware->m_Keys['W'] = true;
    frame();
    Check((player->GetTransform().GetPosition() - previous).Length() > 0.09f &&
        player->GetAnimationController().GetState() == State::Jog, "W drives actual movement and Jog");
    Check(player->GetColliders().front().capsule.StartPoint == player->GetMovement().GetCapsule().StartPoint,
        "body collider follows current transform");
    previous = player->GetTransform().GetPosition();
    hardware->m_Keys[VK_LCONTROL] = true;
    frame();
    const float walkDistance = (player->GetTransform().GetPosition() - previous).Length();
    Check(walkDistance > 0.04f && walkDistance < 0.06f && player->GetAnimationController().GetState() == State::Walk,
        "Ctrl drives actual Walk and speed");
    hardware->m_Keys[VK_LCONTROL] = false;
    hardware->m_Keys[VK_LSHIFT] = true;
    previous = player->GetTransform().GetPosition();
    frame();
    Check((player->GetTransform().GetPosition() - previous).Length() > 0.14f &&
        player->GetAnimationController().GetState() == State::Run, "Shift drives actual Run");

    hardware->m_Keys = {};
    hardware->m_Keys[VK_SPACE] = true;
    frame();
    Check(!player->GetMovement().IsGrounded() && player->GetAnimationController().GetState() == State::JumpStart,
        "Space drives actual jump and animation");
    const float jumpVelocity = player->GetMovement().GetVerticalVelocity();
    frame();
    Check(player->GetMovement().GetVerticalVelocity() < jumpVelocity, "holding Space does not repeat jump");
    hardware->m_Keys = {};
    bool landed = false;
    for (int index = 0; index < 120; ++index)
    {
        frame();
        landed = landed || player->GetMovement().DidLandThisFrame();
    }
    const int landingFrames = static_cast<int>(std::ceil(player->GetAnimationController().GetDurationSeconds(State::Land) * 60.0f)) + 2;
    for (int index = 0; index < landingFrames; ++index) frame();
    Check(landed && player->GetMovement().IsGrounded() &&
        player->GetAnimationController().GetState() == State::Idle, "actual landing returns to Idle");

    hardware->m_Keys['W'] = true;
    hardware->m_Keys[VK_F1] = true;
    previous = player->GetTransform().GetPosition();
    const Vector3 previousCamera = sceneView->GetCamera().GetPosition();
    frame();
    Check(!sceneView->UsesMouseLook() && !player->IsInputEnabled() &&
        dynamic_cast<FreeCameraController*>(sceneView->GetCameraController()), "F1 selects actual free controller");
    Check(player->GetTransform().GetPosition() == previous &&
        (sceneView->GetCamera().GetPosition() - previousCamera).Length() > 0.09f,
        "W moves camera and leaves player still in free mode");
    frame();
    Check(dynamic_cast<FreeCameraController*>(sceneView->GetCameraController()) != nullptr, "F1 hold keeps mode");
    hardware->m_Keys = {};
    frame();
    hardware->m_Keys[VK_F1] = true;
    frame();
    Check(sceneView->UsesMouseLook() && player->IsInputEnabled() &&
        dynamic_cast<GameplayCameraController*>(sceneView->GetCameraController()), "F1 returns to actual third-person controller");
    hardware->m_Keys = {};
    hardware->m_Keys['W'] = true;
    previous = player->GetTransform().GetPosition();
    frame();
    Check((player->GetTransform().GetPosition() - previous).Length() > 0.09f, "player input restored");

    // 外部編集は、無効化中でも次の Update を待たず Body を同期する。
    player->SetActive(false);
    const float previousCapsuleRadius = player->GetMovement().GetCapsule().Radius;
    auto editedTransform = player->GetTransform();
    editedTransform.SetPosition({12.0f, 8.0f, -12.0f});
    editedTransform.SetScale({1.5f, 1.5f, 1.5f});
    player->SetTransform(editedTransform);
    Check(player->GetTransform().GetPosition() == editedTransform.GetPosition(), "external edit keeps airborne position");
    Check(player->GetColliders().front().capsule.StartPoint == player->GetMovement().GetCapsule().StartPoint &&
        std::abs(player->GetMovement().GetCapsule().Radius - previousCapsuleRadius * 1.5f) < 0.0001f,
        "inactive character edit synchronizes capsule");

    manager->m_CurrentScene.reset();
    ResourceManager::GetInstance()->Shutdown();
    renderer->Shutdown();
    std::cout << "Actual gameplay movement and F1 checks passed.\n";
}
