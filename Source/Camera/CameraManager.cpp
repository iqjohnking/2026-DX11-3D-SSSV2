#include "Camera/CameraManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <utility>

#include <Windows.h>

#include "Camera/CameraCollisionQuery.h"
#include "Camera/CameraInteractionState.h"
#include "Camera/GameplayCameraController.h"
#include "Graphics/Device/Renderer.h"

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

CameraManager::CameraManager() = default;
CameraManager::~CameraManager() = default;

// プレイヤーを追従するゲームプレイ用カメラを設定する。
void CameraManager::ConfigureGameplay(
    const ObjectManager& objects,
    std::weak_ptr<PlayableCharacterBase> player)
{
    m_Objects = &objects;
    m_Player = std::move(player);

    if (!CreateGameplayController())
    {
        OutputDebugStringA("Failed to configure the camera controller.\n");
    }
}

bool CameraManager::ApplyAreaCameraSettings(const AreaCameraSettings& settings)
{
    if (!GameplayCameraController::IsValidAreaCameraSettings(settings)) return false;

    if (m_GameplayController && !m_GameplayController->ApplyAreaCameraSettings(settings)) return false;

    m_AreaCameraSettings = settings;
    return true;
}

// 開発モードの切り替え要求を Game から受け取る。
#if defined(_DEBUG)
bool CameraManager::SetEditorCameraEnabled(bool isEnabled)
{
    if (IsEditorCameraActive() == isEnabled) return true;
    if (!m_Objects || m_SavedCutsceneCamera || IsPhotoModeActive()) return false;

    if (isEnabled)
    {
        m_SavedEditorCamera = m_Camera;
        m_EditorController.ResetFromCamera(m_Camera);
        ClearHitShake();
    }
    else
    {
        // 編集中に変更したクリップ距離は残し、視点だけ元へ戻す。
        m_SavedEditorCamera->SetPerspective(m_SavedEditorCamera->GetFieldOfView(), m_Camera.GetNearPlane(), m_Camera.GetFarPlane());
        m_Camera = *m_SavedEditorCamera;
        m_SavedEditorCamera.reset();
    }
    return true;
}
#endif

void CameraManager::SetGameplayCameraSettings(const GameplayCameraSettings& settings)
{
    m_GameplayCameraSettings = settings;
    ClearHitShake();
    if (m_GameplayController)
    {
        m_GameplayController->SetAutoTurnSettings(settings.AutoTurn);
    }
}

void CameraManager::SetCameraPreferences(const CameraPreferences& preferences)
{
    m_Preferences = preferences;
    if (m_GameplayController)
    {
        m_GameplayController->SetCameraPreferences(preferences);
    }
}

// ===== 開始 =====

bool CameraManager::BeginPhotoMode(const FreeCameraControllerSettings& settings)
{
    if (m_SavedPhotoCamera) return true;

    if (!m_PhotoController.SetSettings(settings)) return false;

    ClearHitShake();
    m_SavedPhotoCamera = m_Camera;
    m_PhotoController.ResetFromCamera(m_Camera);
    return true;
}

bool CameraManager::BeginCutscene()
{
    if (!IsGameplayCameraActive() || !m_GameplayController) return false;

    m_SavedCutsceneCamera = m_Camera;
    ClearHitShake();
    return true;
}

// ===== 毎フレーム =====

// 今カメラを動かしている用途に従って視点を更新する。写真モードは暫停中に UpdatePhotoMode が進める。
void CameraManager::Update(float deltaTime)
{
    if (m_SavedCutsceneCamera)
    {
        // 視点は演出に任せ、演出が始めた揺れだけを進める。
        AdvanceDirectionalShake(deltaTime);
        return;
    }
#if defined(_DEBUG)
    if (IsEditorCameraActive())
    {
        m_EditorController.Update(m_Camera, deltaTime);
        ClearHitShake();
        return;
    }
#endif

    if (m_GameplayController)
    {
        m_GameplayController->SetShotOffset(m_Shots.GetShotOffset());
        // 運鏡に隠れて見えない間の操作で、終わった後の向きがずれないようにする。
        m_GameplayController->SetLookEnabled(!m_Shots.IsFacingTarget());
        m_GameplayController->Update(m_Camera, deltaTime);
    }

    if (!IsGameplayCameraActive() || IsPhotoModeActive())
    {
        ClearHitShake();
        return;
    }
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    if (m_DollyZoomSeconds > 0.0f)
    {
        m_DollyZoomElapsedSeconds = std::min(m_DollyZoomElapsedSeconds + deltaTime, m_DollyZoomSeconds);
    }
    AdvanceDirectionalShake(deltaTime);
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
            const Vector3 cameraPosition = GetRenderCamera().GetPosition();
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
    m_GameplayController.reset();
    m_Player.reset();
    m_Objects = nullptr;
    m_Camera = Camera{};
    ClearHitShake();
    m_DollyZoomSeconds = 0.0f;
    m_DollyZoomElapsedSeconds = 0.0f;
    m_Shots = CameraShotPlayer{};

    m_AreaCameraSettings = AreaCameraSettings{};
#if defined(_DEBUG)
    m_SavedEditorCamera.reset();
    m_EditorController.SetSettings(FreeCameraControllerSettings{});
#endif
}

void CameraManager::ClearHitShake()
{
    m_ActiveHitShake = HitStrength::None;
    m_PendingHitShake = HitStrength::None;
    m_HitShakeElapsedSeconds = 0.0f;
    m_DirectionalShakeSeconds = 0.0f;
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

    // 演出が最後に見ていた物と主役が一緒に映る位置へ置く（無理なら演出前の角度）。視野角と傾きは演出前へ戻す。
    const std::optional<Camera> placed = PlaceGameplayCamera(m_Camera.GetPosition(), m_Camera.GetTarget());
    m_Camera = placed ? *placed : *m_SavedCutsceneCamera;
    m_SavedCutsceneCamera.reset();
}

std::optional<Camera> CameraManager::PlaceGameplayCamera(const Vector3& position, const Vector3& target)
{
    if (!m_SavedCutsceneCamera || !m_GameplayController) return std::nullopt;

    const float previousYaw = m_GameplayController->GetYaw();
    const float previousPitch = m_GameplayController->GetPitch();
    const auto place = [this](float yaw, float pitch)
    {
        Camera camera = *m_SavedCutsceneCamera;
        m_GameplayController->SnapToAngles(yaw, pitch);
        m_GameplayController->SetShotOffset({});
        m_GameplayController->Update(camera, 0.0f);
        return camera;
    };

    // 主役・見せていた物・カメラが一直線に並ぶ向き。見せていた物が主役自身なら、演出の視線の向きを使う。
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    Vector3 forward = target - position;
    if (player)
    {
        constexpr float kMinFocusDistance = 1.0f;
        const Vector3 toTarget = target - player->GetWorldPosition();
        if (toTarget.x * toTarget.x + toTarget.z * toTarget.z > kMinFocusDistance * kMinFocusDistance) forward = toTarget;
    }
    if (forward.x * forward.x + forward.z * forward.z > 1.0e-6f)
    {
        const float yaw = std::atan2(forward.x, forward.z);
        if (const std::optional<float> pitch = FindFramingPitch(*m_SavedCutsceneCamera, yaw, target)) return place(yaw, *pitch);
    }
    // 一緒に映せない時は、演出前の角度へ戻す。
    return place(previousYaw, previousPitch);
}

// ===== 細部 =====

std::optional<float> CameraManager::FindFramingPitch(const Camera& base, float yaw, const Vector3& target) const
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!player || !renderer || !m_GameplayController) return std::nullopt;

    const float width = static_cast<float>(renderer->GetWidth());
    const float height = static_cast<float>(renderer->GetHeight());
    const float minPitch = DirectX::XMConvertToRadians(m_GameplayController->GetSettings().MinPitchDegrees);
    constexpr float kPitchStep = DirectX::XMConvertToRadians(5.0f);
    // 映るまで俯角を浅くしていく（視線を target の側へ上げる）。
    for (float pitch = m_GameplayController->GetPitch(); ; pitch = std::max(pitch - kPitchStep, minPitch))
    {
        GameplayCameraController trial = *m_GameplayController;
        Camera camera = base;
        trial.SnapToAngles(yaw, pitch);
        trial.SetShotOffset({});
        trial.Update(camera, 0.0f);
        if (camera.ProjectToScreen(target, width, height) && camera.ProjectToScreen(player->GetWorldPosition(), width, height))
        {
            return pitch;
        }
        if (pitch <= minPitch) return std::nullopt;
    }
}

void CameraManager::TurnGameplayCamera(const Vector3& target, float seconds)
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (!player || !m_GameplayController || !IsGameplayCameraActive()) return;

    // ロックオン中は、ロックの構図が向きを決める。
    if (player->GetLockOnTargetPosition().has_value()) return;

    const Vector3 forward = target - player->GetWorldPosition();
    if (forward.x * forward.x + forward.z * forward.z <= 1.0e-6f) return;

    const float yaw = std::atan2(forward.x, forward.z);
    // 一緒に映せない時も、向きだけは合わせる。
    const float pitch = FindFramingPitch(m_Camera, yaw, target).value_or(m_GameplayController->GetPitch());
    m_GameplayController->TurnToAngles(yaw, pitch, seconds);
}

std::optional<float> CameraManager::GetGameplayMovementYaw() const
{
    // 視線基準を選んだ場合、役者側の Camera 視線による計算を使う。
    if (!IsGameplayCameraActive() || !m_GameplayController || m_Preferences.IsCameraViewMovementEnabled) return std::nullopt;

    return m_GameplayController->GetYaw();
}

Camera CameraManager::GetRenderCamera() const
{
    Camera camera = m_Camera;
    // 滑軌変焦：視野角を狭めた分だけ注視点から引き、注視点の物の大きさを保つ。写真モードでは掛けない。
    if (m_DollyZoomSeconds > 0.0f && !IsPhotoModeActive())
    {
        const float progress = m_DollyZoomElapsedSeconds / m_DollyZoomSeconds;
        const float eased = progress * progress * (3.0f - 2.0f * progress);
        const float startFieldOfView = m_Camera.GetFieldOfView();
        const float fieldOfView = startFieldOfView * std::lerp(1.0f, m_DollyZoomFieldOfViewScale, eased);
        const Vector3& target = m_Camera.GetTarget();
        const Vector3 back = m_Camera.GetPosition() - target;
        const float scale = std::tan(startFieldOfView * 0.5f) / std::tan(fieldOfView * 0.5f);
        camera.SetView(target + back * scale, target);
        camera.SetPerspective(fieldOfView, m_Camera.GetNearPlane(), m_Camera.GetFarPlane());
    }
    if (IsGameplayCameraActive())
    {
        if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock())
        {
            if (m_Shots.ApplyCharacterRelative(camera, player->GetWorldPosition()) && m_AreaCameraSettings.Arm.IsCollisionEnabled)
            {
                const Vector3 target = camera.GetTarget();
                const Vector3 back = camera.GetPosition() - target;
                float hitT = 0.0f;
                if (CameraCollisionQuery::RaycastCameraBlock(*m_Objects, {target, camera.GetPosition()}, hitT, player.get()))
                {
                    const float distance = back.Length();
                    const float safe = std::max(camera.GetNearPlane(), distance * hitT - m_AreaCameraSettings.Arm.CollisionMargin);
                    camera.SetView(target + back * std::min(1.0f, safe / distance), target);
                }
            }
            m_Shots.ApplyRenderOffsets(camera, *player);
        }
    }
    // 振りの向きの揺れ：向きを画面の左右・上下へ写し、その線の上で往復させる。
    if (m_DirectionalShakeSeconds > 0.0f)
    {
        const Vector3 position = camera.GetPosition();
        const Vector3 target = camera.GetTarget();
        Vector3 forward = target - position;
        const float distance = forward.Length();
        Vector3 right = Vector3::Up.Cross(forward);
        if (distance > 1.0e-4f && right.LengthSquared() > 1.0e-8f)
        {
            forward /= distance;
            right.Normalize();
            const Vector3 up = forward.Cross(right);
            Vector3 onScreen = right * m_DirectionalShakeDirection.Dot(right) + up * m_DirectionalShakeDirection.Dot(up);
            // 画面の奥へ振った時は向きが定まらないので、上下に揺らす。
            onScreen = (onScreen.LengthSquared() > 1.0e-4f) ? onScreen / onScreen.Length() : up;
            const float progress = m_DirectionalShakeElapsedSeconds / m_DirectionalShakeSeconds;
            const float angle = DirectX::XMConvertToRadians(m_DirectionalShakeDegrees) * (1.0f - progress) *
                std::sin(progress * DirectX::XM_2PI * m_DirectionalShakeCycles);
            camera.SetView(position, target + onScreen * (distance * std::tan(angle)));
        }
    }
    if (m_ActiveHitShake == HitStrength::None) return camera;

    const CameraShakeSettings::Profile& profile = GetHitShakeProfile(m_ActiveHitShake);
    const float progress = m_HitShakeElapsedSeconds / profile.DurationSeconds;
    const float phase = progress * DirectX::XM_2PI * profile.Cycles;
    const float angle = DirectX::XMConvertToRadians(profile.AmplitudeDegrees) * (1.0f - progress);

    // 描画用の注視点だけをずらし、追従や照準には元のカメラを使う。
    const Vector3 position = camera.GetPosition();
    const Vector3 target = camera.GetTarget();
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

// 現在の設定を引き継ぎ、通常の追従を作る。
bool CameraManager::CreateGameplayController()
{
    if (m_GameplayController)
    {
        m_AreaCameraSettings = m_GameplayController->GetAreaCameraSettings();
        if (!m_GameplayController->IsFieldOfViewTransitionActive())
        {
            m_AreaCameraSettings.FieldOfViewDegrees = DirectX::XMConvertToDegrees(m_Camera.GetFieldOfView());
        }
    }
    if (!m_Objects) return false;

    std::unique_ptr<GameplayCameraController> controller = std::make_unique<GameplayCameraController>(*m_Objects, m_Player);
    if (!controller->ApplyAreaCameraSettings(m_AreaCameraSettings)) return false;

    controller->SetCameraPreferences(m_Preferences);
    controller->SetAutoTurnSettings(m_GameplayCameraSettings.AutoTurn);
    controller->ResetFromCamera(m_Camera);
    m_GameplayController = std::move(controller);
    return true;
}

bool CameraManager::IsAreaCameraMovementBasisChanged(const AreaCameraSettings& settings) const
{
    if (settings.Mode != m_AreaCameraSettings.Mode) return true;
    if (settings.Mode != AreaCameraMode::FixedAngle) return false;
    return settings.YawDegrees != m_AreaCameraSettings.YawDegrees ||
        settings.PositionYaw != m_AreaCameraSettings.PositionYaw;
}

void CameraManager::StartShot(const CameraShotSettings& shot, bool isHeldThroughRun, const CharacterBase* owner,
    std::optional<Vector3> focusTarget)
{
    const Camera current = shot.CharacterRelative.has_value() ? GetRenderCamera() : m_Camera;
    const auto player = m_Player.lock();
    if (player && shot.CharacterRelative.has_value() && shot.CharacterRelative->IsTargetAxisEnabled && !focusTarget.has_value())
    {
        if (!owner)
        {
            focusTarget = player->GetLockOnTargetPosition();
        }
        else if (owner != player.get())
        {
            focusTarget = owner->GetWorldPosition();
        }
    }
    m_Shots.StartShot(shot, current, player.get(), isHeldThroughRun, owner, focusTarget);
    if (!owner && shot.CharacterRelative.has_value() && shot.CharacterRelative->IsTargetAxisEnabled && focusTarget.has_value())
    {
        // 運鏡が画面を覆うまでの間に回し終える。
        TurnGameplayCamera(*focusTarget, shot.BlendInSeconds);
    }
    if (shot.Shake.Cycles > 0.0f)
    {
        StartDirectionalShake(Vector3::Up, shot.Shake.AmplitudeDegrees, shot.Shake.DurationSeconds, shot.Shake.Cycles);
    }
}

void CameraManager::StartShotByName(std::string_view name, const CharacterBase* owner, bool canHoldThroughRun,
    std::optional<Vector3> focusTarget)
{
    const auto shot = m_ShotPresets.find(name);
    if (shot == m_ShotPresets.end()) return;

    StartShot(shot->second, canHoldThroughRun && shot->second.IsHeldThroughRun, owner, focusTarget);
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

void CameraManager::StartDollyZoom(float seconds, float fieldOfViewScale)
{
    if (!std::isfinite(seconds) || !std::isfinite(fieldOfViewScale) || fieldOfViewScale <= 0.0f) return;

    // 0 秒は始めから終わりの構図にする。
    m_DollyZoomSeconds = std::max(seconds, 1.0e-3f);
    m_DollyZoomElapsedSeconds = (seconds > 0.0f) ? 0.0f : m_DollyZoomSeconds;
    m_DollyZoomFieldOfViewScale = fieldOfViewScale;
}

void CameraManager::AdvanceDirectionalShake(float deltaTime)
{
    if (m_DirectionalShakeSeconds <= 0.0f || !std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    m_DirectionalShakeElapsedSeconds += deltaTime;
    if (m_DirectionalShakeElapsedSeconds >= m_DirectionalShakeSeconds)
    {
        m_DirectionalShakeSeconds = 0.0f;
    }
}

void CameraManager::StartDirectionalShake(const Vector3& worldDirection, float amplitudeDegrees, float seconds, float cycles)
{
    if ((!IsGameplayCameraActive() && !m_SavedCutsceneCamera) || IsPhotoModeActive()) return;
    if (!std::isfinite(seconds) || seconds <= 0.0f || !std::isfinite(amplitudeDegrees) || amplitudeDegrees <= 0.0f ||
        !std::isfinite(cycles) || worldDirection.LengthSquared() <= 1.0e-8f) return;

    // 同じ命中で予約された被弾の揺れと混ぜない。
    m_ActiveHitShake = HitStrength::None;
    m_PendingHitShake = HitStrength::None;
    m_DirectionalShakeDirection = worldDirection;
    m_DirectionalShakeDirection.Normalize();
    m_DirectionalShakeDegrees = amplitudeDegrees;
    m_DirectionalShakeSeconds = seconds;
    m_DirectionalShakeCycles = cycles;
    m_DirectionalShakeElapsedSeconds = 0.0f;
}

const CameraShakeSettings::Profile& CameraManager::GetHitShakeProfile(HitStrength strength) const
{
    if (strength == HitStrength::Heavy)
    {
        return m_GameplayCameraSettings.HitShake.Heavy;
    }
    return m_GameplayCameraSettings.HitShake.Medium;
}

bool CameraManager::IsGameplayCameraActive() const
{
#if defined(_DEBUG)
    if (IsEditorCameraActive()) return false;
#endif
    return m_Objects && !m_SavedCutsceneCamera && !IsPhotoModeActive();
}
