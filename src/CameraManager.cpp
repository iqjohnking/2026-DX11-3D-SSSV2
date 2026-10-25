#include "CameraManager.h"
#include "GameplayCameraController.h"
#include "VictoryCameraController.h"

#include <Windows.h>
#include <utility>
#if defined(_DEBUG)
#include "InputActions.h"
#endif

// 共通の相機管理インスタンスを取得する。
std::shared_ptr<CameraManager> CameraManager::GetInstance()
{
    static std::shared_ptr<CameraManager> instance(new CameraManager());
    return instance;
}

std::optional<float> CameraManager::GetGameplayMovementYaw() const
{
    // 視線基準を選んだ場合、役者側の Camera 視線による計算を使う。
    if (!IsGameplayCameraActive() || m_PlayerPreferences.CameraViewMovement) return std::nullopt;
    const auto* gameplay = dynamic_cast<const GameplayCameraController*>(m_CameraController.get());
    if (!gameplay) return std::nullopt;
    return gameplay->GetYaw();
}

// 相機・追従先・各モードの設定を初期状態に戻す。
void CameraManager::Reset()
{
    EndPhotoMode();
    m_CameraController.reset();
    m_Player.reset();
    m_Objects = nullptr;
    m_Collision = nullptr;
    m_Camera = Camera{};
    m_FreeCameraMode = false;
    m_AreaCameraSettings = AreaCameraSettings{};
    m_FreeCameraSettings = FreeCameraControllerSettings{};
}

// プレイヤーを追従するゲームプレイ用相機を設定する。
void CameraManager::ConfigureGameplay(
    const ObjectManager& objects,
    const CollisionSystem& collision,
    std::weak_ptr<PlayableCharacterBase> player)
{
    m_Objects = &objects;
    m_Collision = &collision;
    m_Player = std::move(player);
    m_FreeCameraMode = false;
    if (!SelectCameraController()) OutputDebugStringA("Failed to configure the camera controller.\n");
}

// 調整値を引き継ぎ、自由相機または第三者視点の制御に切り替える。
bool CameraManager::SelectCameraController()
{
    if (auto* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get()))
    {
        m_AreaCameraSettings = gameplay->GetAreaCameraSettings();
        if (!gameplay->IsFieldOfViewTransitionActive())
            m_AreaCameraSettings.FieldOfViewDegrees = DirectX::XMConvertToDegrees(m_Camera.GetFieldOfView());
    }
    else if (auto* free = dynamic_cast<FreeCameraController*>(m_CameraController.get()))
        m_FreeCameraSettings = free->GetSettings();

    std::unique_ptr<CameraControllerBase> controller;
    if (m_FreeCameraMode)
    {
        auto free = std::make_unique<FreeCameraController>();
        if (!free->SetSettings(m_FreeCameraSettings)) return false;
        controller = std::move(free);
    }
    else
    {
        if (!m_Objects || !m_Collision) return false;
        auto gameplay = std::make_unique<GameplayCameraController>(*m_Objects, *m_Collision, m_Player);
        if (!gameplay->ApplyAreaCameraSettings(m_AreaCameraSettings)) return false;
        gameplay->SetPlayerPreferences(m_PlayerPreferences);
        controller = std::move(gameplay);
    }
    controller->ResetFromCamera(m_Camera);
    m_CameraController = std::move(controller);
    return true;
}

bool CameraManager::ApplyAreaCameraSettings(const AreaCameraSettings& settings)
{
    if (!GameplayCameraController::IsValidAreaCameraSettings(settings)) return false;
    if (auto* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get());
        gameplay && !gameplay->ApplyAreaCameraSettings(settings))
        return false;
    m_AreaCameraSettings = settings;
    return true;
}

// F1 の視点切り替えを管理する。操作可否は Game が更新前に設定する。
#if defined(_DEBUG)
void CameraManager::HandleInput()
{
    if (!m_Objects || IsVictoryCameraActive()) return;
    if (InputActions::GetInstance()->IsPressed(InputAction::ToggleCameraMode))
    {
        m_FreeCameraMode = !m_FreeCameraMode;
        if (!SelectCameraController())
        {
            m_FreeCameraMode = !m_FreeCameraMode;
            OutputDebugStringA("Failed to switch the camera controller.\n");
        }
    }
}
#endif

// 現在の制御に従って相機の視点を更新する。
void CameraManager::Update(float deltaTime)
{
    if (m_CameraController)
        m_CameraController->Update(m_Camera, deltaTime);
}


void CameraManager::SetPlayerPreferences(const PlayerPreferencesData& preferences)
{
    m_PlayerPreferences = preferences;
    if (auto* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get()))
        gameplay->SetPlayerPreferences(preferences);
}
bool CameraManager::BeginPhotoMode(const FreeCameraControllerSettings& settings)
{
    if (m_SavedPhotoCamera) return true;
    if (!m_PhotoController.SetSettings(settings)) return false;
    m_SavedPhotoCamera = m_Camera;
    m_PhotoController.ResetFromCamera(m_Camera);
    return true;
}
void CameraManager::UpdatePhotoMode(float deltaTime)
{
    if (m_SavedPhotoCamera) m_PhotoController.Update(m_Camera, deltaTime);
}
void CameraManager::EndPhotoMode()
{
    if (!m_SavedPhotoCamera) return;
    m_Camera = *m_SavedPhotoCamera;
    m_SavedPhotoCamera.reset();
}

bool CameraManager::BeginVictory(const DirectX::SimpleMath::Matrix& playerWorld, const VictoryCameraSettings& settings)
{
    auto controller = std::make_unique<VictoryCameraController>();
    if (!controller->Initialize(m_Camera, playerWorld, settings)) return false;
    EndPhotoMode();
    m_CameraController = std::move(controller);
    m_FreeCameraMode = false;
    return true;
}

bool CameraManager::IsVictoryCameraActive() const
{
    return dynamic_cast<const VictoryCameraController*>(m_CameraController.get()) != nullptr;
}

bool CameraManager::IsVictoryFinished() const
{
    const auto* controller = dynamic_cast<const VictoryCameraController*>(m_CameraController.get());
    return controller && controller->IsFinished();
}
