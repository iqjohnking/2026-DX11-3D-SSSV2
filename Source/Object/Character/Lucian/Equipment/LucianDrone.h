#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <string>

#include "Camera/CameraInteractionSettings.h"
#include "Collision/AttackSettings.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Object/Character/CharacterFaction.h"
#include "Object/Transform.h"

struct BulletType;
class BulletManager;
class CollisionSystem;
class ParticleEffect;
class StaticModel;
class Shader;
// Draw が主役の距離フェードを参照で受け取る。
struct AlphaDitherParams;

/// 通常射撃の設定。発射口のオフセットは子機の向きを基準にしたワールド単位の距離で、前方は素材の +X。
struct LucianDroneShootingSettings
{
    float IntervalSeconds = 0.0f;
    /// 弾の外見の名前。空なら子機の球モデルを使う。
    std::string BulletStyle;
    float BulletSpeed = 0.0f;
    float BulletLifetimeSeconds = 0.0f;
    float BulletRadius = 0.0f;
    float AimRayDistance = 0.0f;
    // 3D の非ロック時、カメラの仰角がこの値（度）以上のときだけ画面中央を狙い、それ未満は主役の正面へ水平に撃つ。
    float AimPitchThresholdDegrees = 0.0f;
    // 正面と画面中央の狙いを切り替えるときの補間時間（秒）。
    float AimTransitionSeconds = 0.0f;
    DirectX::SimpleMath::Vector3 MuzzleOffset{};
    DirectX::SimpleMath::Vector3 BulletDiffuse{};
    DirectX::SimpleMath::Vector3 BulletEmission{};
    AttackSettings Attack{};
    CameraInteractionSettings CameraInteraction{};
    // 弾が当たったときの粒子効果（particles.json の名前）。空は出さない。
    std::string HitEffect;
    // 弾を発射したときの粒子効果。空は出さない。
    std::string MuzzleEffect;
};

/// 子機の追従・掴み・射撃の設定。通常の追従位置は 3D ではカメラの水平視線を前方（-Z）とする。
/// 2D の待機中やカメラの水平視線が取れない場合は、Lucian の追従用の向きを使う。
struct LucianDroneSettings
{
    DirectX::SimpleMath::Vector3 Offset{};
    // 位置の追従の速さ（1/秒）。値が大きいほど速く近づく。
    float FollowSpeed = 0.0f;
    // 3D で移動中の遅れ（速度 / 追従の速さ）を打ち消す割合。0 は従来どおり、1 は等速移動で遅れない。
    float FollowLead = 0.0f;
    float CatchUpDistance = 0.0f;
    // 連続射撃中の追従先（Offset と同じ座標）と速さ。主役の身側へ素早く寄る。
    DirectX::SimpleMath::Vector3 FireOffset{};
    float FireFollowSpeed = 0.0f;
    // 目標方向への旋回の速さ（1/秒）。値が大きいほど速く向きを合わせる。
    float RotationSpeed = 0.0f;
    // 3D で左右どちらの後方に付くかを切り替えたあと、次に切り替えられるまでの最短時間（秒）。
    float SideSwitchCooldownSeconds = 0.0f;
    // 反対側へ移るために必要な、照準線からの距離の差（ワールド単位）。
    float SideSwitchMargin = 0.0f;
    // 待機中の上下の漂い。振幅（ワールド単位）と 1 秒あたりの往復回数。連続射撃中と手の中では漂わない。
    float HoverAmplitude = 0.0f;
    float HoverFrequency = 0.0f;
    // 3D で上を向いたとき、カメラの支点を子機へ寄せるか。
    bool IsAimCameraFollowEnabled = false;
    // 寄せる速さ（1/秒）。0 なら寄せない。
    float AimCameraFollowSpeed = 0.0f;
    // モデルの最大辺をこの直径へ拡縮する。
    float DisplayDiameter = 0.0f;
    // 2D の環軌道。中心は主役の足元から OrbitHeight2D だけ上。
    float OrbitDistance2D = 0.0f;
    float OrbitHeight2D = 0.0f;
    // 2D で狙う方向へ回り込む角速度（度／秒）。一定の速さで回り、目標で止まる。
    float OrbitAngularSpeed2D = 0.0f;
    // 2D で照準入力を受け付ける最小値。
    float AimDeadZone2D = 0.0f;
    // 空中で掴まれるとき、左手へ直進する速さ（ワールド単位／秒）と、手に届いたとみなす距離。
    float GrabSpeed = 0.0f;
    float GrabDistance = 0.0f;
    // 掴まれている間の、左手からの位置（Lucian の向きの座標、前方は -Z）。
    DirectX::SimpleMath::Vector3 HandOffset{};
    LucianDroneShootingSettings Shooting{};
};

/// Lucian が所有する射撃武器。入力の判断は本体が行い、姿勢を渡す。
class LucianDrone final
{
public:
    /// bullets は持ち主と同じ世界の弾。世界は持ち主より長く生きる。
    explicit LucianDrone(BulletManager& bullets);
    ~LucianDrone();

    /// 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(const LucianDroneSettings& settings, std::string& error);

    void SetSpawnPositionAboveHead(const DirectX::SimpleMath::Vector3& headPosition);
    void SnapToFollowPosition(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw);
    /// 遮蔽と照準線から追従する側を選ぶ。目標位置は正後方を通る円弧上を移動し、子機は壁を避けながらそこへ向かう。
    void Update(const DirectX::SimpleMath::Vector3& characterPosition, const DirectX::SimpleMath::Vector3& characterVelocity,
        float characterYaw, float deltaTime, const DirectX::SimpleMath::Vector3* aimPosition = nullptr);
    /// 平面内の円軌道に沿って追従位置を決め、壁の手前に収める。機首は渡された照準点へ向ける。
    void Update2D(const DirectX::SimpleMath::Vector3& characterPosition,
        const DirectX::SimpleMath::Vector3& direction, const DirectX::SimpleMath::Vector3& planeNormal,
        float deltaTime, const DirectX::SimpleMath::Vector3& aimPosition);
    /// 左手に handOffset（Lucian の向きの座標）を足した位置へ GrabSpeed で近づき、GrabDistance 以内に入ったら手に固定する。
    /// Update または Update2D に戻ると手から外れ、それぞれの追従位置へ移る。
    void UpdateGrab(const DirectX::SimpleMath::Vector3& handPosition, const DirectX::SimpleMath::Vector3& handOffset, float characterYaw, float deltaTime,
        const DirectX::SimpleMath::Vector3* aimPosition);
    /// 飛行の遅れを含まない、いま付いている側（円弧上）の追従位置。
    DirectX::SimpleMath::Vector3 GetCurrentFollowPosition(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw) const
    {
        return GetFollowPosition(characterPosition, characterYaw, m_SideBlend);
    }
    DirectX::SimpleMath::Vector3 GetOrbitCenter2D(const DirectX::SimpleMath::Vector3& characterPosition) const;
    bool IsInHand() const { return m_IsInHand; }
    const DirectX::SimpleMath::Vector3& GetHandOffset() const { return m_Settings.HandOffset; }
    /// 最後の更新で受け取った照準点。
    const std::optional<DirectX::SimpleMath::Vector3>& GetAimPosition() const { return m_AimPosition; }
    /// 今の機体の向きでの砲口のワールド座標。
    DirectX::SimpleMath::Vector3 GetMuzzlePosition() const;
    /// 機体を照準へ向け直し、砲口から照準点への単位ベクトルを返す。照準点がなければ砲口の向き。
    /// 機体と砲口の間に地形があるときは撃てないので nullopt。
    std::optional<DirectX::SimpleMath::Vector3> AimMuzzle();
    /// 子機の現在のワールド座標。掴んでいる場合は左手に追従した位置を返す。
    DirectX::SimpleMath::Vector3 GetWorldPosition() const;

    float GetAimDeadZone2D() const { return m_Settings.AimDeadZone2D; }
    bool IsAimCameraFollowEnabled() const { return m_Settings.IsAimCameraFollowEnabled; }
    float GetAimCameraFollowSpeed() const { return m_Settings.AimCameraFollowSpeed; }
    float GetAimRayDistance() const { return m_Settings.Shooting.AimRayDistance; }
    float GetAimPitchThresholdDegrees() const { return m_Settings.Shooting.AimPitchThresholdDegrees; }
    float GetAimTransitionSeconds() const { return m_Settings.Shooting.AimTransitionSeconds; }
    /// 砲口から照準点へ撃つ。照準点がなければ砲口の向きを使い、機体と砲口の間に地形があれば発射しない。
    /// 弾を BulletManager に登録する。キャラクターへの命中は faction の敵対相手に限る。
    void Fire(CharacterFaction faction);
    /// 通常射撃の継続を切り替える。射撃間隔は子機が管理する。
    bool TryToggleContinuousFire();
    /// 発射間隔を deltaTime 秒だけ進め、連射中なら発射時に faction を弾へ渡す。
    void UpdateShooting(CharacterFaction faction, float deltaTime);
    void StopFiring() { m_IsContinuousFireEnabled = false; }
    bool IsContinuousFireEnabled() const { return m_IsContinuousFireEnabled; }

    /// 無人機は主役の付属物。距離フェードは主役が使っているものをそのまま受け取り、本体は独自の設定を持たない。
    /// 発射する子弾は別の物体なので、カメラ設定を別に持つ。
    void Draw(const AlphaDitherParams& alphaDither, float cameraOpacity, const DirectX::SimpleMath::Matrix& visualOffset);
    void DrawShadow(const DirectX::SimpleMath::Matrix& visualOffset);
    void SetOutline(const OutlineSettings& outline) { m_Appearance.Outline = outline; }

#if defined(_DEBUG)
    const CameraInteractionSettings& GetBulletCameraInteraction() const { return m_Settings.Shooting.CameraInteraction; }
    void SetBulletCameraInteraction(const CameraInteractionSettings& settings) { m_Settings.Shooting.CameraInteraction = settings; }
    void SetAimCameraFollowEnabled(bool isEnabled) { m_Settings.IsAimCameraFollowEnabled = isEnabled; }
    // 試験用。漂いを一時的に止める。保存はしない。
    bool IsHoverEnabled() const { return m_IsHoverEnabled; }
    void SetHoverEnabled(bool isEnabled) { m_IsHoverEnabled = isEnabled; }
#endif

private:
    void UpdatePose(const DirectX::SimpleMath::Vector3& targetPosition, float facingYaw, float deltaTime,
        const DirectX::SimpleMath::Vector3* aimPosition);
    // 機体中心から照準点を向く回転（yaw と素材のローカル Z 回転）。照準点が中心と重なるときは false。
    bool GetAimRotation(const DirectX::SimpleMath::Vector3& aimPosition, float& yaw, float& roll) const;
    // 3D の付く側（±1）を遮蔽と照準線で決め、円弧上の連続値を寄せる。
    void UpdateSide(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw, float deltaTime,
        const DirectX::SimpleMath::Vector3* aimPosition);
    // 円弧上の追従位置に漂いと先回りを足し、主役側の壁の手前に止めた追従先。
    DirectX::SimpleMath::Vector3 UpdateFollowTarget(const DirectX::SimpleMath::Vector3& characterPosition,
        const DirectX::SimpleMath::Vector3& characterVelocity, float characterYaw, float deltaTime);
    // origin から targetPosition の間に地形があれば、半径ぶん手前へ寄せた位置を返す。
    DirectX::SimpleMath::Vector3 ClampToWall(const DirectX::SimpleMath::Vector3& origin,
        const DirectX::SimpleMath::Vector3& targetPosition) const;
    // 漂いの上方向のずらし。時間を進め、射撃の開始・停止では FollowSpeed で強さを寄せる。
    DirectX::SimpleMath::Vector3 UpdateHover(float deltaTime);
    // side は -1 から +1 の連続値。+1 が設定どおりの側。
    DirectX::SimpleMath::Vector3 GetFollowPosition(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw, float side) const;
    // 連続射撃中は FireFollowSpeed で素早く身側へ寄る。
    float GetCurrentFollowSpeed() const { return m_IsContinuousFireEnabled ? m_Settings.FireFollowSpeed : m_Settings.FollowSpeed; }

    DirectX::SimpleMath::Vector3 m_OrbitDirection2D{};
    // 最後の UpdatePose で受け取った照準点。Fire が使う。
    std::optional<DirectX::SimpleMath::Vector3> m_AimPosition;
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    ModelAppearance m_Appearance;
    BulletManager& m_Bullets;
    std::shared_ptr<BulletType> m_BulletType;
    std::unique_ptr<ParticleEffect> m_MuzzleEffect;
    float m_SecondsUntilNextShot = 0.0f;
    // 付きたい側（±1）、切り替え後の待ち時間、実際の位置に使う連続値。
    float m_Side = 1.0f;
    float m_SideSwitchCooldown = 0.0f;
    float m_SideBlend = 1.0f;
    float m_HoverSeconds = 0.0f;
    float m_HoverWeight = 1.0f;
    bool m_IsHoverEnabled = true;
    LucianDroneSettings m_Settings{};
    TransformNode m_Pose;
    // 掴んでいる間の原点は手。照準の向きはゲーム側がワールド基準で決める。
    std::shared_ptr<TransformNode> m_HandPose;
    DirectX::SimpleMath::Matrix GetWorldMatrix() const;
    void SetLocalRotation(const DirectX::SimpleMath::Vector3& rotation);
    bool m_IsTransformInitialized = false;
    bool m_IsCatchUpActive = false;
    bool m_IsContinuousFireEnabled = false;
    bool m_IsInHand = false;
    // 前のフレームで UpdateGrab を使ったか。手に届く前に離された場合も含む。
    bool m_IsGrabbing = false;
};
