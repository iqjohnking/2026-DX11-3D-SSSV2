#include <Windows.h>
#include <GameInput.h>
#include <wrl/client.h>
#include <SimpleMath.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>
#include <span>
#include <string>
#include <iostream>
#include <cstdlib>
#include <cmath>
#include <limits>

// 入力と場面のフレーム境界を再現する。ハードウェアやウィンドウは使わない。
#define private public
#include "InputManager.h"
#include "GameObjectCollection.h"
#undef private
#include "InputActions.h"
#include "CollisionSystem.h"
#include "CharacterMovementComponent.h"
#include "GameplayCameraController.h"
#include "PlayableCharacterBase.h"
#include "CameraManager.h"
#include "../src/InputManager.cpp"
#include "../src/GameObjectCollection.cpp"

HRESULT WINAPI GameInput::v3::GameInputInitialize(REFIID, LPVOID* result)
{
    *result = nullptr;
    return E_NOTIMPL;
}

// この検査は場面管理を使わず、プレイヤーの移動基準となる実際の Camera を渡す。
static Camera* s_MovementCamera = nullptr;
std::shared_ptr<CameraManager> CameraManager::GetInstance()
{
    static auto instance = std::shared_ptr<CameraManager>(new CameraManager());
    return instance;
}
Camera* CameraManager::GetCurrentCamera() const { return s_MovementCamera; }

using namespace DirectX::SimpleMath;
using namespace InputAPI;

void Check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
bool Near(float first, float second, float tolerance = 0.002f)
{
    return std::abs(first - second) <= tolerance;
}
StageCollisionData Floor(float extent = 20.0f)
{
    StageCollisionData data;
    data.WalkableSurfaces.push_back({{{{-extent, 0.0f, -extent}, {-extent, 0.0f, extent},
        {extent, 0.0f, extent}, {extent, 0.0f, -extent}}}});
    return data;
}
Collider Box(const Vector3& position, const Vector3& size)
{
    Collider box;
    box.type = ColliderType::OBB;
    box.kind = ColliderKind::Stage;
    box.obb = SetOBB(Vector3::Zero, position, size.x, size.y, size.z);
    return box;
}
void Tick(CharacterMovementComponent& movement, Transform& transform, const StageCollisionData& data,
    Vector3 velocity = Vector3::Zero, bool jump = false, float delta = 1.0f / 60.0f)
{
    movement.Update(transform, data, velocity * delta, jump, delta);
}

void CheckPhysics()
{
    auto data = Floor();
    Transform transform;
    CharacterMovementComponent movement;
    transform.SetPosition({0.0f, 4.0f, 0.0f});
    for (int index = 0; index < 120; ++index) Tick(movement, transform, data);
    Check(movement.IsGrounded() && Near(transform.GetPosition().y, 0.0f), "fall and land on finite floor");
    Tick(movement, transform, data, Vector3::Zero, true);
    Check(movement.DidJumpThisFrame() && !movement.IsGrounded() && movement.GetVerticalVelocity() > 0.0f,
        "grounded jump");
    const float firstVelocity = movement.GetVerticalVelocity();
    Tick(movement, transform, data, Vector3::Zero, true);
    Check(!movement.DidJumpThisFrame() && movement.GetVerticalVelocity() < firstVelocity, "no repeated air jump");
    bool landed = false;
    for (int index = 0; index < 90; ++index)
    {
        Tick(movement, transform, data);
        landed = landed || movement.DidLandThisFrame();
    }
    Check(landed && movement.IsGrounded(), "landing transition");

    // 外部の Transform 編集を次の更新へ反映し、古い座標へ戻さない。
    transform.SetPosition({8.0f, 3.0f, 0.0f});
    Tick(movement, transform, data);
    Check(Near(transform.GetPosition().x, 8.0f) && transform.GetPosition().y > 2.9f && !movement.IsGrounded(),
        "transform is authoritative after teleport");
    const Vector3 valid = transform.GetPosition();
    Tick(movement, transform, data, Vector3::Zero, false, std::numeric_limits<float>::quiet_NaN());
    Check(transform.GetPosition() == valid, "invalid frame time does not move");

    // 有限の地面から外へ出たら、透明な無限平面に乗らず落下する。
    transform.SetPosition({19.9f, 0.0f, 0.0f});
    for (int index = 0; index < 30; ++index) Tick(movement, transform, data, {6.0f, 0.0f, 0.0f});
    Check(!movement.IsGrounded() && transform.GetPosition().y < -0.1f, "walk off finite floor");

    data.Platforms.push_back(Box({0.0f, 1.0f, 2.0f}, {4.0f, 2.0f, 1.0f}));
    transform.SetPosition({0.0f, 0.0f, 0.0f});
    for (int index = 0; index < 90; ++index) Tick(movement, transform, data, {0.0f, 0.0f, 6.0f});
    Check(transform.GetPosition().z < 1.25f && Near(transform.GetPosition().y, 0.0f), "solid wall blocks movement");
    transform.SetPosition({0.0f, 0.0f, 0.0f});
    for (int index = 0; index < 12; ++index) Tick(movement, transform, data, {6.0f, 0.0f, 6.0f}, index == 0);
    Check(transform.GetPosition().y > 0.5f && transform.GetPosition().x > 0.5f, "air wall contact retains jump and tangent");

    // 高い箱を下からジャンプして通過しない。
    data = Floor();
    data.Platforms.push_back(Box({0.0f, 2.7f, 0.0f}, {4.0f, 0.3f, 4.0f}));
    transform.SetPosition(Vector3::Zero);
    for (int index = 0; index < 30; ++index) Tick(movement, transform, data, Vector3::Zero, index == 0);
    Check(transform.GetPosition().y < 0.76f, "ceiling blocks upward movement");

    data = Floor();
    data.Platforms.push_back(Box({0.0f, 0.04f, 1.0f}, {4.0f, 0.08f, 1.0f}));
    transform.SetPosition(Vector3::Zero);
    for (int index = 0; index < 12; ++index) Tick(movement, transform, data, {0.0f, 0.0f, 6.0f});
    Check(Near(transform.GetPosition().y, 0.08f) && transform.GetPosition().z > 0.9f, "step below 0.1");
    data.Platforms[0] = Box({0.0f, 0.1f, 1.0f}, {4.0f, 0.2f, 1.0f});
    transform.SetPosition(Vector3::Zero);
    for (int index = 0; index < 12; ++index) Tick(movement, transform, data, {0.0f, 0.0f, 6.0f});
    Check(transform.GetPosition().z < 0.5f && Near(transform.GetPosition().y, 0.0f), "step above 0.1 blocks");

    data = Floor();
    Collider cylinder;
    cylinder.type = ColliderType::Cylinder;
    cylinder.cylinder = {{0.0f, 0.5f, 0.0f}, 1.0f, 1.0f};
    data.Platforms.push_back(cylinder);
    transform.SetPosition({0.0f, 3.0f, 0.0f});
    for (int index = 0; index < 120; ++index) Tick(movement, transform, data);
    Check(movement.IsGrounded() && Near(transform.GetPosition().y, 1.0f), "cylinder top landing");

    data = Floor();
    data.Ramps.push_back(SetRamp(Vector3::Zero, 0.0f, 4.0f, 1.0f, 6.0f, 2.0f, 1.0f));
    transform.SetPosition({0.0f, 0.0f, -4.0f});
    for (int index = 0; index < 110; ++index) Tick(movement, transform, data, {0.0f, 0.0f, 3.0f});
    Check(movement.IsGrounded() && Near(transform.GetPosition().y, 1.0f) && transform.GetPosition().z > 1.0f,
        "walk up ramp to flat top");
    for (int index = 0; index < 110; ++index) Tick(movement, transform, data, {0.0f, 0.0f, -3.0f});
    Check(movement.IsGrounded() && transform.GetPosition().y < 0.1f, "walk down ramp");
    data.Ramps[0] = SetRamp(Vector3::Zero, DirectX::XM_PIDIV2, 4.0f, 1.0f, 6.0f, 2.0f, 1.0f);
    transform.SetPosition({-4.0f, 0.0f, 0.0f});
    for (int index = 0; index < 100; ++index) Tick(movement, transform, data, {3.0f, 0.0f, 0.0f});
    Check(movement.IsGrounded() && transform.GetPosition().y > 0.9f, "rotated ramp support");

    // 二体の速度・姿勢と接地状態を共有しない。
    CharacterMovementComponent otherMovement;
    Transform other;
    other.SetPosition({8.0f, 0.0f, 0.0f});
    Tick(otherMovement, other, data);
    Tick(movement, transform, data, Vector3::Zero, true);
    Check(otherMovement.IsGrounded() && Near(otherMovement.GetVerticalVelocity(), 0.0f), "independent movement state");
}

class TestObject final : public ObjectBase {};
class TestPlayer final : public PlayableCharacterBase
{
public:
    TestPlayer() : PlayableCharacterBase(10) {}
    void Draw() override {}
protected:
    void OnDeath() override {}
};

void CheckQueriesAndCamera(InputManager& hardware)
{
    const auto actions = InputActions::GetInstance();
    GameObjectCollection objects;
    CollisionSystem collision(objects);
    auto player = std::make_unique<TestPlayer>();
    const auto id = player->GetId();
    TestPlayer* playerView = player.get();
    objects.Add(std::move(player));
    auto wall = std::make_unique<TestObject>();
    auto& blocker = wall->AddCollider(Box({0.0f, 1.5f, 3.0f}, {10.0f, 3.0f, 0.4f}));
    const auto blockerId = blocker.GetId();
    TestObject* wallView = wall.get();
    objects.Add(std::move(wall));
    objects.BeginFrame();
    Check(collision.CollectStageCollision().Platforms.size() == 1, "collect stage colliders only");
    float hit = 0.0f;
    Check(collision.RaycastStage({{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 5.0f}}, hit) && Near(hit, 0.56f), "stage nearest raycast");
    wallView->FindCollider(blockerId)->Trigger = true;
    Check(collision.CollectStageCollision().Platforms.empty() &&
        !collision.RaycastStage({{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 5.0f}}, hit), "trigger excluded from movement and camera");
    wallView->FindCollider(blockerId)->Trigger = false;
    wallView->FindCollider(blockerId)->Enabled = false;
    Check(collision.CollectStageCollision().Platforms.empty(), "disabled shape excluded");
    wallView->FindCollider(blockerId)->Enabled = true;

    Camera camera;
    s_MovementCamera = &camera;
    GameplayCameraController controller(objects, collision, id);
    controller.ResetFromCamera(camera);
    controller.Update(camera, 1.0f / 60.0f);
    Check(camera.GetPosition().z < 2.8f && camera.GetPosition().z > 0.0f, "camera obstacle shortening");
    Check(Near(camera.GetTarget().y, 1.0f), "camera pivot follows target");
    wallView->SetActive(false);
    controller.Update(camera, 1.0f);
    Check(camera.GetPosition().z > 4.8f, "camera extends after blocker removal");
    const Vector3 beforeLook = camera.GetPosition();
    hardware.m_Keys['L'] = true;
    actions->Update(hardware);
    controller.Update(camera, 0.1f);
    Check((camera.GetPosition() - beforeLook).Length() > 0.1f, "IJKL orbit");
    hardware.m_Keys = {};
    hardware.m_Mouse.DeltaX = 50;
    actions->Update(hardware);
    controller.Update(camera, 0.1f);
    Check(camera.GetPosition().x > 0.1f, "ordinary mouse orbit without Ctrl or button");
    hardware.m_Mouse.DeltaX = 0;
    hardware.m_Keys['C'] = true;
    actions->Update(hardware);
    controller.Update(camera, 0.1f);
    Check(std::abs(camera.GetPosition().x) < 0.01f && camera.GetPosition().z > 4.8f, "C resets behind player");
    hardware.m_Keys = {};
    hardware.m_PreviousKeys = {};
    hardware.m_Mouse.DeltaX = 10;
    actions->Update(hardware);
    controller.Update(camera, 0.1f);
    hardware.m_Mouse.DeltaX = 0;
    hardware.m_Mouse.State.buttons = GameInputMouseMiddleButton;
    actions->Update(hardware);
    controller.Update(camera, 0.1f);
    Check(std::abs(camera.GetPosition().x) < 0.01f, "middle mouse resets behind player");

    hardware.m_Mouse = {};
    hardware.m_Keys = {};
    hardware.m_PreviousKeys = {};
    hardware.m_Keys['W'] = true;
    actions->Update(hardware);
    const Vector3 direction = playerView->GetMoveDirection();
    Check(direction.z < -0.99f, "W uses camera horizontal forward");
    playerView->SetInputEnabled(false);
    Check(playerView->GetMoveDirection() == Vector3::Zero, "free-camera mode disables player input");
    playerView->SetInputEnabled(true);
    hardware.m_Keys['D'] = true;
    actions->Update(hardware);
    Check(Near(playerView->GetMoveDirection().Length(), 1.0f), "camera-relative diagonal keeps unit speed");
    hardware.m_Keys = {};
    hardware.m_PreviousKeys = {};
    hardware.m_Keys[VK_F1] = true;
    actions->Update(hardware);
    Check(actions->IsPressed(InputAction::ToggleCameraMode), "F1 mode pressed");
    hardware.m_PreviousKeys = hardware.m_Keys;
    actions->Update(hardware);
    Check(!actions->IsPressed(InputAction::ToggleCameraMode), "F1 hold does not repeat mode switch");
    playerView->GetTransform().SetPosition({2.0f, 0.0f, 0.0f});
    controller.Update(camera, 0.1f);
    Check(Near(camera.GetTarget().x, 2.0f), "camera follows current transform");
    objects.Remove(*playerView);
    objects.EndFrame();
    const Vector3 saved = camera.GetPosition();
    controller.Update(camera, 0.1f);
    Check(camera.GetPosition() == saved, "removed camera target is safe");
    s_MovementCamera = nullptr;
}

int main()
{
    CheckPhysics();
    const auto hardware = InputManager::GetInstance();
    hardware->m_Active = true;
    hardware->m_TransitionsResetThisFrame = false;
    CheckQueriesAndCamera(*hardware);
    std::cout << "Movement/camera checks passed.\n";
}
