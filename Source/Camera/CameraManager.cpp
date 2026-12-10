#include "Camera/CameraManager.h"

#include <array>
#include <cmath>
#include <span>
#include <utility>

#include <Windows.h>

#include "Camera/CameraCollisionQuery.h"
#include "Camera/CameraInteractionState.h"
#include "Camera/GameplayCameraController.h"
#include "Camera/VictoryCameraController.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/ObjectManager.h"

using DirectX::SimpleMath::Vector3;

// ===== 準備 =====

// 共通のカメラ管理インスタンスを取得する。
std::shared_ptr<CameraManager> CameraManager::GetInstance()
{
    static std::shared_ptr<CameraManager> instance(new CameraManager());
    return instance;
}

// プレイヤーを追従するゲームプレイ用カメラを設定する。
void CameraManager::ConfigureGameplay(
    const ObjectManager& objects,
    std::weak_ptr<PlayableCharacterBase> player)
{
    m_Objects = &objects;
    m_Player = std::move(player);

    if (!SelectCameraController())
    {
        OutputDebugStringA("Failed to configure the camera controller.\n");
    }
}

bool CameraManager::ApplyAreaCameraSettings(const AreaCameraSettings& settings)
{
    if (!GameplayCameraController::IsValidAreaCameraSettings(settings)) return false;

    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get());
        gameplay && !gameplay->ApplyAreaCameraSettings(settings))
    {
        return false;
    }
#if defined(_DEBUG)
    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_SavedEditorController.get()))
    {
        if (!gameplay->ApplyAreaCameraSettings(settings)) return false;
    }
#endif
    m_AreaCameraSettings = settings;
    return true;
}

// 開発モードの切り替え要求を Game から受け取る。
#if defined(_DEBUG)
bool CameraManager::SetEditorCameraEnabled(bool isEnabled)
{
    if (IsEditorCameraActive() == isEnabled) return true;
    if (!m_Objects || IsVictoryCameraActive() || IsPhotoModeActive()) return false;

    if (isEnabled)
    {
        std::unique_ptr<FreeCameraController> controller = std::make_unique<FreeCameraController>();
        if (!controller->SetSettings(m_FreeCameraSettings)) return false;

        controller->ResetFromCamera(m_Camera);
        m_SavedEditorCamera = m_Camera;
        m_SavedEditorController = std::move(m_CameraController);
        m_CameraController = std::move(controller);
        ClearHitShake();
    }
    else
    {
        if (const FreeCameraController* controller = dynamic_cast<const FreeCameraController*>(m_CameraController.get()))
        {
            m_FreeCameraSettings = controller->GetSettings();
        }
        // 編集中に変更したクリップ距離は残し、視点だけ元へ戻す。
        m_SavedEditorCamera->SetPerspective(m_SavedEditorCamera->GetFieldOfView(), m_Camera.GetNearPlane(), m_Camera.GetFarPlane());
        m_Camera = *m_SavedEditorCamera;
        m_SavedEditorCamera.reset();
        m_CameraController = std::move(m_SavedEditorController);
    }
    return true;
}
#endif

void CameraManager::SetGameplayCameraSettings(const GameplayCameraSettings& settings)
{
    m_GameplayCameraSettings = settings;
    ClearHitShake();
}

void CameraManager::SetCameraPreferences(const CameraPreferences& preferences)
{
    m_Preferences = preferences;
    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get()))
    {
        gameplay->SetCameraPreferences(preferences);
    }
#if defined(_DEBUG)
    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_SavedEditorController.get()))
    {
        gameplay->SetCameraPreferences(preferences);
    }
#endif
}

// ===== 開始 =====

bool CameraManager::BeginPhotoMode(const FreeCameraControllerSettings& settings)
{
    if (m_SavedPhotoCamera) return true;

    if (!m_PhotoController.SetSettings(settings)) return false;

    ClearHitShake();
    // 編集中もコントローラーを残し、終了時に撮影前の視点へ戻す。
    m_SavedPhotoCamera = m_Camera;
    m_PhotoController.ResetFromCamera(m_Camera);
    return true;
}

bool CameraManager::BeginCutscene()
{
    if (!IsGameplayCameraActive() || !m_CameraController) return false;

    // 通常の追従状態を止め、表示用カメラだけ演出に渡す。
    m_SavedCutsceneCamera = m_Camera;
    ClearHitShake();
    return true;
}

bool CameraManager::BeginVictory(const DirectX::SimpleMath::Matrix& playerWorld, const VictoryCameraSettings& settings)
{
#if defined(_DEBUG)
    if (IsEditorCameraActive()) SetEditorCameraEnabled(false);
#endif
    std::unique_ptr<VictoryCameraController> controller = std::make_unique<VictoryCameraController>();
    if (!controller->Initialize(m_Camera, playerWorld, settings)) return false;

    EndPhotoMode();
    m_CameraController = std::move(controller);

    ClearHitShake();
    return true;
}

// ===== 毎フレーム =====

// 現在の制御に従ってカメラの視点を更新する。
void CameraManager::Update(float deltaTime)
{
    if (m_SavedCutsceneCamera) return;

    if (GameplayCameraController* gameplay = dynamic_cast<GameplayCameraController*>(m_CameraController.get()))
    {
        gameplay->SetShotOffset(m_Shots.GetShotOffset());
    }
    if (m_CameraController)
    {
        m_CameraController->Update(m_Camera, deltaTime);
    }

    if (!IsGameplayCameraActive() || IsPhotoModeActive())
    {
        ClearHitShake();
        return;
    }
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    if (m_ActiveHitShake != HitStrength::None)
    {
        m_HitShakeElapsedSeconds += deltaTime;
        if (m_HitShakeElapsedSeconds >= GetHitShakeProfile(m_ActiveHitShake).DurationSeconds)
        {
            m_ActiveHitShake = HitStrength::None;
        }
    }

    // 同じフレームの命中は、最も強い揺れだけをそのフレームから表示する。
    if (m_PendingHitShake != HitStrength::None && m_PendingHitShake >= m_ActiveHitShake)
    {
        m_ActiveHitShake = m_PendingHitShake;
        m_HitShakeElapsedSeconds = 0.0f;
    }
    m_PendingHitShake = HitStrength::None;
}

// ゲームプレイ用カメラからプレイヤーの Capsule 軸（両端と中央）への視線を作り、有効な物体の不透明度を更新する。
// ゲームプレイ用カメラでない間や Photo Mode 中は視線を作らず、物体を元へ戻す。
void CameraManager::UpdateOcclusion(float deltaTime)
{
    if (!m_Objects) return;

    const CameraOcclusionSettings& settings = m_GameplayCameraSettings.Occlusion;
    std::array<Segment, 3> rays{};
    std::span<const Segment> segments;
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (settings.IsEnabled && IsGameplayCameraActive() && !IsPhotoModeActive() && player && player->IsAlive())
    {
        for (const Collider& collider : player->GetColliders())
        {
            if (!collider.IsEnabled || collider.type != ColliderType::Body || collider.shape != ColliderShape::Capsule)
            {
                continue;
            }
            const Vector3 start = collider.capsule.StartPoint;
            const Vector3 end = collider.capsule.EndPoint;
            const Vector3 center = (start + end) * 0.5f;
            const Vector3 cameraPosition = m_Camera.GetPosition();
            rays = {{{cameraPosition, start}, {cameraPosition, center}, {cameraPosition, end}}};
            segments = rays;
            break;
        }
    }
    for (const std::shared_ptr<ObjectBase>& object : m_Objects->GetObjects())
    {
        // カメラと関わらない物体（UI・スプライトなど）は状態を持たないので飛ばす。
        CameraInteractionState* camera = object->GetCameraInteractionState();
        if (!camera)
        {
            continue;
        }
        if (!settings.IsEnabled)
        {
            camera->ResetFade();
            continue;
        }
        bool isOccluding = false;
        if (object->IsActive() && object.get() != player.get() && camera->GetSettings().IsOcclusionFadeEnabled)
        {
            isOccluding = CameraCollisionQuery::IsCameraOccluding(*object, segments);
        }
        const CameraOcclusionSettings::Profile& profile = settings.Get(camera->GetOcclusionGroup());
        camera->UpdateFade(isOccluding, profile.Opacity, profile.FadeRatePerSecond, profile.RestoreRatePerSecond, deltaTime);
    }
}

void CameraManager::UpdatePhotoMode(float deltaTime)
{
    if (m_SavedPhotoCamera)
    {
        m_PhotoController.Update(m_Camera, deltaTime);
    }
}

// ===== 終了 =====

// カメラ・追従先・各モードの設定を初期状態に戻す。
void CameraManager::Reset()
{
    EndPhotoMode();
    m_SavedCutsceneCamera.reset();
    m_CameraController.reset();
    m_Player.reset();
    m_Objects = nullptr;
    m_Camera = Camera{};
    ClearHitShake();
    m_Shots = CameraShotPlayer{};

    m_AreaCameraSettings = AreaCameraSettings{};
#if defined(_DEBUG)
    m_SavedEditorCamera.reset();
    m_SavedEditorController.reset();
    m_FreeCameraSettings = FreeCameraControllerSettings{};
#endif
}

void CameraManager::ClearHitShake()
{
    m_ActiveHitShake = HitStrength::None;
    m_PendingHitShake = HitStrength::None;
    m_HitShakeElapsedSeconds = 0.0f;
}

void CameraManager::EndPhotoMode()
{
    if (!m_SavedPhotoCamera) return;

    m_Camera = *m_SavedPhotoCamera;
    m_SavedPhotoCamera.reset();
}

void CameraManager::EndCutscene()
{
    if (!m_SavedCutsceneCamera) return;

    m_Camera = *m_SavedCutsceneCamera;
    m_SavedCutsceneCamera.reset();
}

void CameraManager::CancelVictory()
{
    if (IsVictoryCameraActive() && !SelectCameraController())
    {
        OutputDebugStringA("Failed to restore the gameplay camera.\n");
    }
}

void CameraManager::FinishVictory()
{
    if (VictoryCameraController* controller = dynamic_cast<VictoryCameraController*>(m_CameraController.get()))
    {
        controller->Finish();
    }
}

// ===== 細部 =====

std::optional<float> CameraManager::GetGameplayMovementYaw() const
{
    // 視線基準を選んだ場合、役者側の Camera 視線による計算を使う。
    if (!IsGameplayCameraActive() || m_Preferences.IsCameraViewMovementEnabled) return std::nullopt;

    const GameplayCameraController* gameplay = dynamic_cast<const GameplayCameraController*>(m_CameraController.get());
    if (!gameplay) return std::nullopt;

    return gameplay->GetYaw();
}

Camera CameraManager::GetRenderCamera() const
{
    Camera camera = m_Camera;
    if (m_ActiveHitShake == HitStrength::None) return camera;

    const CameraShakeSettings::Profile& profile = GetHitShakeProfile(m_ActiveHitShake);
    const float progress = m_HitShakeElapsedSeconds / profile.DurationSeconds;
    const float phase = progress * DirectX::XM_2PI * profile.Cycles;
    const float angle = DirectX::XMConvertToRadians(profile.AmplitudeDegrees) * (1.0f - progress);

    // 描画用の注視点だけをずらし、追従や照準には元のカメラを使う。
    const Vector3& position = m_Camera.GetPosition();
    const Vector3& target = m_Camera.GetTarget();
    Vector3 forward = target - position;
    const float distance = forward.Length();
    // 位置と注視点が重なる場合は、向きを決められないので揺らさない。
    constexpr float kMinShakeDistance = 1.0e-4f;
    if (distance <= kMinShakeDistance) return camera;

    forward /= distance;
    Vector3 right = Vector3::Up.Cross(forward);
    // 真上・真下を向く場合は右方向が定まらないので揺らさない。
    constexpr float kMinRightLengthSquared = 1.0e-8f;
    if (right.LengthSquared() <= kMinRightLengthSquared) return camera;

    right.Normalize();
    const Vector3 up = forward.Cross(right);
    const Vector3 offset = (right * std::cos(phase) + up * std::sin(phase)) * (distance * std::tan(angle));
    camera.SetView(position, target + offset);
    return camera;
}

// 現在の設定を引き継ぎ、ゲーム用コントローラーを作る。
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
    if (!m_Objects) return false;

    std::unique_ptr<GameplayCameraController> controller = std::make_unique<GameplayCameraController>(*m_Objects, m_Player);
    if (!controller->ApplyAreaCameraSettings(m_AreaCameraSettings)) return false;

    controller->SetCameraPreferences(m_Preferences);
    controller->ResetFromCamera(m_Camera);
    m_CameraController = std::move(controller);
    return true;
}

bool CameraManager::IsAreaCameraMovementBasisChanged(const AreaCameraSettings& settings) const
{
    if (settings.Mode != m_AreaCameraSettings.Mode) return true;
    if (settings.Mode != AreaCameraMode::FixedAngle) return false;
    return settings.YawDegrees != m_AreaCameraSettings.YawDegrees ||
        settings.PositionYaw != m_AreaCameraSettings.PositionYaw;
}

// 揺れを予約し、同じフレームでは最も強い要求を使う。
void CameraManager::RequestShake(HitStrength strength)
{
    if (strength != HitStrength::Medium && strength != HitStrength::Heavy) return;
    if (!IsGameplayCameraActive() || IsPhotoModeActive()) return;

    // 振幅または時間が 0 なら揺れを再生しない。
    const CameraShakeSettings::Profile& profile = GetHitShakeProfile(strength);
    if (profile.AmplitudeDegrees <= 0.0f || profile.DurationSeconds <= 0.0f) return;

    if (strength > m_PendingHitShake)
    {
        m_PendingHitShake = strength;
    }
}

const CameraShakeSettings::Profile& CameraManager::GetHitShakeProfile(HitStrength strength) const
{
    if (strength == HitStrength::Heavy)
    {
        return m_GameplayCameraSettings.HitShake.Heavy;
    }
    return m_GameplayCameraSettings.HitShake.Medium;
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

bool CameraManager::IsGameplayCameraActive() const
{
#if defined(_DEBUG)
    if (IsEditorCameraActive()) return false;
#endif
    return m_Objects && !m_SavedCutsceneCamera && !IsVictoryCameraActive() && !IsPhotoModeActive();
}
