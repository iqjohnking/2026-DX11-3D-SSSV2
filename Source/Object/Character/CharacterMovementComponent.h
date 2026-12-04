#pragma once

#include <optional>
#include "Collision/CollisionGeometry.h"
#include "Object/Character/AreaMovementSettings.h"

class Transform;
struct StageCollisionData;

// キャラクターの重力・接地・地形との移動解算。入力・カメラ・アニメーションは扱わない。
// 永続する位置は ObjectBase の Transform だけが持つ。
class CharacterMovementComponent final
{
public:
    // 足元の段差を登れる高さ。0.5 倍の建物の屋上の縁（0.3）まで登れる。
    static constexpr float kMaxStepHeight = 0.3f;
    // cos(50度)。全種類の地面で共通の、歩ける最も急な面。これより急な面は乗れば滑り落ちる。
    static constexpr float kWalkableNormalY = 0.64278761f;
    struct Settings
    {
        // 調整値は各キャラクターの設定ファイルから設定する。
        float Gravity = 0.0f;
        float JumpVelocity = 0.0f;
        float BodyPushWeight = 0.0f; // 0 は押されない。自分の移動は止めない。
    };
    const Settings& GetSettings() const { return m_Settings; }
    bool SetSettings(const Settings& settings);
    void ApplyAreaMovementSettings(const AreaMovementSettings& settings) { m_AreaSettings = settings; }
    const AreaMovementSettings& GetAreaMovementSettings() const { return m_AreaSettings; }
    Vector3 ConstrainAreaDirection(const Vector3& direction) const;
    Vector3 GetRailPathDirection(const Vector3& position, float axisInput) const;
    Vector3 CalculateAreaRailCorrection(const Vector3& position, float deltaTime) const;
    void SetLocalBounds(const BoundingBoxAABB& bounds) { m_LocalBounds = bounds; }
    // 動作を中断しても、ジャンプと落下の上下速度は保持する。
    void ResetVerticalVelocity() { m_Velocity.y = 0.0f; }
    void StopHorizontalMovement()
    {
        m_Velocity.x = 0.0f;
        m_Velocity.z = 0.0f;
        m_SlopeSlideVelocity = Vector3::Zero;
    }
    // 水平速度はワールド単位/秒。上下速度はジャンプと重力で更新する。
    // allowLedgeFall は動作側が指定する。false でも空中移動やジャンプは止めない。
    // verticalVelocity 指定時は重力の代わりにその速度を使う。0 は空中で高度を保つ。
    // canJumpAfterLedge は動作側が離地直後の地上ジャンプを許可した場合に指定する。
    void Update(
        Transform& transform,
        const StageCollisionData& collision,
        const Vector3& horizontalVelocity,
        bool isJumpRequested,
        float deltaTime,
        std::optional<float> airJumpVelocity = std::nullopt,
        bool canFallOffLedge = true,
        bool isRailAlignRequested = false,
        std::optional<float> verticalVelocity = std::nullopt,
        bool canJumpAfterLedge = false);
    // 外力は入力速度より優先し、時間とともに減衰する。上向き速度は開始時に一度だけ適用する。
    void StartKnockback(const Vector3& velocity, float seconds);
    // riseSeconds で height まで持ち上げ、その後 holdSeconds だけ同じ高さで浮いたままにする。
    void StartLift(float height, float riseSeconds, float holdSeconds = 0.0f);
    void StopLift();
    bool IsLiftActive() const { return m_LiftElapsedSeconds < m_LiftSeconds; }
    bool IsKnockbackActive() const { return m_KnockbackRemaining > 0.0f; }
    // 今のノックバックの速度。残り時間に比例して弱まる移動側の計算と同じ。終了後はゼロ。
    Vector3 GetKnockbackVelocity() const
    {
        if (!IsKnockbackActive()) return Vector3::Zero;

        return m_KnockbackVelocity * (m_KnockbackRemaining / m_KnockbackSeconds);
    }
    bool IsGrounded() const { return m_IsGrounded; }
    // 歩けない急斜面に乗って滑り落ちている。接地ではないのでジャンプはできない。
    bool IsOnSteepSlope() const { return m_IsOnSteepSlope; }
    bool HasLandedThisFrame() const { return m_HasLandedThisFrame; }
    bool HasJumpedThisFrame() const { return m_HasJumpedThisFrame; }
    bool HasDoubleJumpedThisFrame() const { return m_HasDoubleJumpedThisFrame; }
    // 移動前の足元。二段ジャンプの演出を、その場に残すために使う。
    const Vector3& GetJumpStartPosition() const { return m_JumpStartPosition; }
    // 衝突で制限された動作・重力・斜面滑りの速度。接地補正の位置差は含めない。
    Vector3 GetVelocity() const { return m_Velocity + m_SlopeSlideVelocity; }
    const BoundingCapsule& GetCapsule() const { return m_Capsule; }
    // 地形だけで補正量を制限する。入力速度・外力時間・着地イベントは更新しない。
    Vector3 ConstrainBodyPush(const Transform& transform, const StageCollisionData& collision, const Vector3& displacement) const;
    void SyncBodyPosition(Transform& transform, const StageCollisionData& collision);

private:
    struct MovementStep;
    Settings m_Settings{};
    float m_LiftHeight = 0.0f;
    // 上昇にかける秒数。m_LiftSeconds は上昇と静止を合わせた全体の秒数。
    float m_LiftRiseSeconds = 0.0f;
    float m_LiftSeconds = 0.0f;
    float m_LiftElapsedSeconds = 0.0f;
    AreaMovementSettings m_AreaSettings{};
    Vector3 m_KnockbackVelocity{};
    float m_KnockbackSeconds = 0.0f;
    float m_KnockbackRemaining = 0.0f;
    bool m_IsKnockbackLaunchPending = false;
    BoundingBoxAABB m_LocalBounds{{-0.3f, 0.0f, -0.3f}, {0.3f, 1.8f, 0.3f}};
    BoundingCapsule m_Capsule{};
    Vector3 m_Velocity{};
    // 斜面による速度は毎ステップ再計算し、落下速度へ累積しない。
    Vector3 m_SlopeSlideVelocity{};
    bool m_IsGrounded = false;
    bool m_IsOnSteepSlope = false;
    bool m_HasLandedThisFrame = false;
    bool m_HasJumpedThisFrame = false;
    bool m_HasDoubleJumpedThisFrame = false;
    Vector3 m_JumpStartPosition{};
    bool m_IsPhysicsFrameAvailable = false;
};
