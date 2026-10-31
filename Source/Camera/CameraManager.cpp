#include "Camera/CameraManager.h"

#include <utility>

#include <Windows.h>

#include "Camera/GameplayCameraController.h"
#include "Camera/VictoryCameraController.h"
#if defined(_DEBUG)
#include "Input/InputActions.h"
#endif

// 共通のカメラ管理インスタンスを取得する。
std::shared_ptr<CameraManager> CameraManager::GetInstance()
{
    static std::shared_ptr<CameraManager> instance(new CameraManager());
    return instance;
}

std::optional<float> CameraManager::GetGameplayMovementYaw() const
{
    // 視線基準を選んだ場合、役者側の Camera 視線による計算を使う。
    if (!IsGameplayCameraActive() || m_PlayerPreferences.IsCameraViewMovementEnabled) return std::nullopt;

    const GameplayCameraController* gameplay = dynamic_cast<const GameplayCameraController*>(m_CameraController.get());
    if (!gameplay) return std::nullopt;

    return gameplay->GetYaw();
}

// カメラ・追従先・各モードの設定を初期状態に戻す。
void CameraManager::Reset()
{
    EndPhotoMode();
    m_CameraController.reset();
    m_Player.reset();
    m_Objects = nullptr;
    m_Collision = nullptr;
    m_Camera = Camera{};
    m_IsFreeCameraMode = false;
    m_AreaCameraSettings = AreaCameraSettings{};
    m_FreeCameraSettings = FreeCameraControllerSettings{};
}

// プレイヤーを追従するゲームプレイ用カメラを設定する。
void CameraManager::ConfigureGameplay(
    const ObjectManager& objects,
    const CollisionSystem& collision,
    std::weak_ptr<PlayableCharacterBase> player)
{
    m_Objects = &objects;
    m_Collision = &collision;
    m_Player = std::move(player);
    m_IsFreeCameraMode = false;
    if (!SelectCameraController())
    {
        OutputDebugStringA("Failed to configure the camera controller.\n");
    }
}

// 調整値を引き継ぎ、自由カメラまたは第三者視点の制御に切り替える。
bool CameraManager::SelectCameraController()
{
    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get()))
    {
        m_AreaCameraSettings = gameplay->GetAreaCameraSettings();
        if (!gameplay->IsFieldOfViewTransitionActive())
        {
            m_AreaCameraSettings.FieldOfViewDegrees = DirectX::XMConvertToDegrees(m_Camera.GetFieldOfView());
        }
    }
    else if (FreeCameraController* free = dynamic_cast<FreeCameraController*>(m_CameraController.get()))
    {
        m_FreeCameraSettings = free->GetSettings();
    }

    std::unique_ptr<CameraControllerBase> controller;
    if (m_IsFreeCameraMode)
    {
        std::unique_ptr<FreeCameraController> free = std::make_unique<FreeCameraController>();
        if (!free->SetSettings(m_FreeCameraSettings)) return false;

        controller = std::move(free);
    }
    else
    {
        if (!m_Objects || !m_Collision) return false;

        std::unique_ptr<GameplayCameraController> gameplay = std::make_unique<GameplayCameraController>(*m_Objects, *m_Collision, m_Player);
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

    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get());
        gameplay && !gameplay->ApplyAreaCameraSettings(settings))
    {
        return false;
    }
    m_AreaCameraSettings = settings;
    return true;
}

// F1 の視点切り替えを管理する。操作可否は Game が更新前に設定する。
#if defined(_DEBUG)
void CameraManager::HandleInput()
{
    if (!m_Objects || IsVictoryCameraActive()) return;

    if (const std::shared_ptr<InputActions> input = InputActions::GetInstance(); input && input->IsPressed(InputAction::ToggleCameraMode))
    {
        m_IsFreeCameraMode = !m_IsFreeCameraMode;
        if (!SelectCameraController())
        {
            m_IsFreeCameraMode = !m_IsFreeCameraMode;
            OutputDebugStringA("Failed to switch the camera controller.\n");
        }
    }
}
#endif

// 現在の制御に従ってカメラの視点を更新する。
void CameraManager::Update(float deltaTime)
{
    if (m_CameraController)
    {
        m_CameraController->Update(m_Camera, deltaTime);
    }
}


void CameraManager::SetPlayerPreferences(const PlayerPreferencesData& preferences)
{
    m_PlayerPreferences = preferences;
    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get()))
    {
        gameplay->SetPlayerPreferences(preferences);
    }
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
    if (m_SavedPhotoCamera)
    {
        m_PhotoController.Update(m_Camera, deltaTime);
    }
}
void CameraManager::EndPhotoMode()
{
    if (!m_SavedPhotoCamera) return;

    m_Camera = *m_SavedPhotoCamera;
    m_SavedPhotoCamera.reset();
}

bool CameraManager::BeginVictory(const DirectX::SimpleMath::Matrix& playerWorld, const VictoryCameraSettings& settings)
{
    std::unique_ptr<VictoryCameraController> controller = std::make_unique<VictoryCameraController>();
    if (!controller->Initialize(m_Camera, playerWorld, settings)) return false;

    EndPhotoMode();
    m_CameraController = std::move(controller);
    m_IsFreeCameraMode = false;
    return true;
}

bool CameraManager::IsVictoryCameraActive() const
{
    return dynamic_cast<const VictoryCameraController*>(m_CameraController.get()) != nullptr;
}

bool CameraManager::IsVictoryFinished() const
{
    const VictoryCameraController* controller = dynamic_cast<const VictoryCameraController*>(m_CameraController.get());
    return controller && controller->IsFinished();
}
