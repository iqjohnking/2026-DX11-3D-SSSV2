#pragma once

#include <atomic>

#include <memory>
#include <optional>
#include "Camera/CameraInteractionSettings.h"
#include "Collision/AttackSettings.h"
#include <string>
#include "Graphics/Material/ModelAppearance.h"
#include "Object/Transform.h"

class ObjectManager;
class StaticModel;
class Shader;
// Draw が主役の距離フェードを参照で受け取る。
struct AlphaDitherParams;

// 通常射撃の調整値。位置と距離はワールド単位、発射口の前方は子機素材の +X。
struct LucianDroneShootingSettings
{
    float IntervalSeconds = 0.0f;
    float ProjectileSpeed = 0.0f;
    float ProjectileLifetimeSeconds = 0.0f;
    float ProjectileRadius = 0.0f;
    float AimRayDistance = 0.0f;
    // 3D の非ロック時、カメラの仰角がこの値（度）以上のときだけ画面中央を狙い、それ未満は主役の正面へ水平に撃つ。
    float AimPitchThresholdDegrees = 0.0f;
    // 正面と画面中央の狙いを切り替えるときの補間時間（秒）。
    float AimTransitionSeconds = 0.0f;
    DirectX::SimpleMath::Vector3 MuzzleOffset{};
    DirectX::SimpleMath::Vector3 ProjectileDiffuse{};
    DirectX::SimpleMath::Vector3 ProjectileEmission{};
    AttackSettings Attack{};
    CameraInteractionSettings CameraInteraction{};
};

// 通常時の追従値。Offset は 3D ではカメラの水平視線を前方（-Z）とした座標、2D などでは Lucian のローカル座標。調整値は assets/settings/lucian.json に置く。
struct LucianDroneSettings
{
    DirectX::SimpleMath::Vector3 Offset{};
    // 位置と 2D 周回方向の追従の速さ（1/秒）。値が大きいほど速く近づく。
    float FollowSpeed = 0.0f;
    // 連続射撃中の追従先（Offset と同じ座標）と速さ。主役の身側へ素早く寄る。
    DirectX::SimpleMath::Vector3 FireOffset{};
    float FireFollowSpeed = 0.0f;
    // 目標方向への旋回の速さ（1/秒）。値が大きいほど速く向きを合わせる。
    float RotationSpeed = 0.0f;
    // 3D で左右どちらの後方に付くかを切り替えたあと、次に切り替えられるまでの最短時間（秒）。
    float SideSwitchCooldownSeconds = 0.0f;
    // 3D で上を向いたとき、カメラの支点を子機へ寄せる速さ（1/秒）。0 なら寄せない。
    float AimCameraFollowSpeed = 0.0f;
    // モデルの最大辺をこの直径へ拡縮する。
    float DisplayDiameter = 0.0f;
    // 2D の環軌道。中心は主役の足元から OrbitHeight2D だけ上。
    float OrbitDistance2D = 0.0f;
    float OrbitHeight2D = 0.0f;
    // 空中で掴まれるとき、左手へ直進する速さ（ワールド単位／秒）と、手に届いたとみなす距離。
    float GrabSpeed = 0.0f;
    float GrabDistance = 0.0f;
    // 掴まれている間の、左手からの位置（Lucian の向きの座標、前方は -Z）。
    DirectX::SimpleMath::Vector3 HandOffset{};
    LucianDroneShootingSettings Shooting{};
};

// Lucian が所有する射撃武器。入力の判断は本体が行い、姿勢を渡す。
class LucianDrone final
{
public:
    // 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(const LucianDroneSettings& settings, std::string& error);
    // side は付きたい側（+1 が設定どおり、-1 が反対側）。実際の位置は正後方を通る円弧で followSpeed に従って移る。
    // GetFollowPosition の side は -1 から +1 の連続値。
    void Update(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw, float deltaTime,
        const DirectX::SimpleMath::Vector3* aimPosition = nullptr, float side = 1.0f);
    DirectX::SimpleMath::Vector3 GetFollowPosition(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw, float side) const;
    float GetSideSwitchCooldownSeconds() const { return m_Settings.SideSwitchCooldownSeconds; }
    // 連続射撃中は FireFollowSpeed で素早く身側へ寄る。
    float GetCurrentFollowSpeed() const { return m_IsContinuousFireEnabled ? m_Settings.FireFollowSpeed : m_Settings.FollowSpeed; }
    float GetAimCameraFollowSpeed() const { return m_Settings.AimCameraFollowSpeed; }
    // 飛行の遅れを含まない、いま付いている側（円弧上）の追従位置。
    DirectX::SimpleMath::Vector3 GetCurrentFollowPosition(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw) const
    {
        return GetFollowPosition(characterPosition, characterYaw, m_SideBlend);
    }
    // 平面内で距離を保って移動し、照準は敵の実際の位置へ向ける。
    void Update2D(const DirectX::SimpleMath::Vector3& characterPosition,
        const DirectX::SimpleMath::Vector3& direction, const DirectX::SimpleMath::Vector3& planeNormal,
        float deltaTime, const DirectX::SimpleMath::Vector3& aimPosition);
    DirectX::SimpleMath::Vector3 GetOrbitCenter2D(const DirectX::SimpleMath::Vector3& characterPosition) const;
    // 左手の現在位置へ GrabSpeed で直進し、GrabDistance 以内に入ったら手に固定する。
    // 通常の Update／Update2D へ戻すと手を離れ、FollowSpeed で定位置へ戻る。
    void UpdateGrab(const DirectX::SimpleMath::Vector3& handPosition, float characterYaw, float deltaTime,
        const DirectX::SimpleMath::Vector3* aimPosition);
    bool IsInHand() const { return m_IsInHand; }
    // 発射した弾を集合へ渡す。照準方向はモデルの回転補間を待たずに使う。
    void Fire(ObjectManager& objects);
    // 通常射撃の切替と間隔を子機自身が管理する。Program は未実装。
    bool TryToggleContinuousFire();
    bool TryFireProgram(ObjectManager& objects);
    void UpdateShooting(ObjectManager& objects, float deltaTime);
    float GetAimRayDistance() const { return m_Settings.Shooting.AimRayDistance; }
    float GetAimPitchThresholdDegrees() const { return m_Settings.Shooting.AimPitchThresholdDegrees; }
    float GetAimTransitionSeconds() const { return m_Settings.Shooting.AimTransitionSeconds; }
    void StopFiring() { m_IsContinuousFireEnabled = false; }
    // 掴む位置の解算に使う。キャラクターの空中状態は Lucian 本体が管理する。
    const Transform& GetTransform() const { return m_Transform; }
    // 無人機は主役の付属物。距離フェードは主役が使っているものをそのまま受け取り、本体は独自の設定を持たない。
    // 発射する子弾は別の物体なので、カメラ設定を別に持つ。
    void Draw(const AlphaDitherParams& alphaDither, float cameraOpacity, const DirectX::SimpleMath::Matrix& visualOffset);
    void DrawShadow(const DirectX::SimpleMath::Matrix& visualOffset);
#if defined(_DEBUG)
    void SetProjectileCameraInteraction(const CameraInteractionSettings& settings) { m_Settings.Shooting.CameraInteraction = settings; }
    const CameraInteractionSettings& GetProjectileCameraInteraction() const { return m_Settings.Shooting.CameraInteraction; }
#endif
    void SetOutline(const OutlineSettings& outline) { m_Appearance.Outline = outline; }

private:
    void UpdatePose(const DirectX::SimpleMath::Vector3& targetPosition, float facingYaw, float deltaTime,
        const DirectX::SimpleMath::Vector3* aimPosition, bool isFollowPosition);
    DirectX::SimpleMath::Vector3 m_OrbitDirection2D{};
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    ModelAppearance m_Appearance;
    std::shared_ptr<const StaticModel> m_ProjectileModel;
    std::shared_ptr<const Shader> m_ProjectileShader;
    std::optional<DirectX::SimpleMath::Vector3> m_AimPosition;
    float m_SecondsUntilNextShot = 0.0f;
    // 付く側の連続値。+1 は設定どおり、-1 は反対側。
    float m_SideBlend = 1.0f;
    LucianDroneSettings m_Settings{};
    Transform m_Transform;
    bool m_IsTransformInitialized = false;
    bool m_IsContinuousFireEnabled = false;
    bool m_IsInHand = false;
};
