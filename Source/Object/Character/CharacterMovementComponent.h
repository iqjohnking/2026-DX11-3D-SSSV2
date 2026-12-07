#pragma once

#include <optional>
#include "Collision/CollisionGeometry.h"
#include "Object/Character/AreaMovementSettings.h"

class Transform;
class ObjectBase;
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

    // ===== 準備 =====
    const Settings& GetSettings() const { return m_Settings; }
    bool SetSettings(const Settings& settings);
    void ApplyAreaMovementSettings(const AreaMovementSettings& settings) { m_AreaSettings = settings; }
    const AreaMovementSettings& GetAreaMovementSettings() const { return m_AreaSettings; }
    void SetLocalBounds(const BoundingBoxAABB& bounds) { m_LocalBounds = bounds; }

    // ===== 開始 =====
    // 外力は入力速度より優先し、時間とともに減衰する。上向き速度は開始時に一度だけ適用する。
    void StartKnockback(const Vector3& velocity, float seconds);
    // riseSeconds で height まで持ち上げ、その後 holdSeconds だけ同じ高さで浮いたままにする。
    void StartLift(float height, float riseSeconds, float holdSeconds = 0.0f);

    // ===== 毎フレーム =====
    // 動作側がこの更新で求める移動。指定しない項目は既定値のまま渡す。
    struct MoveRequest
    {
        // ワールド単位/秒。上下速度はジャンプと重力で更新する。
        Vector3 HorizontalVelocity{};
        bool IsJumpRequested = false;
        // 空中で指定すると二段ジャンプとして上下速度を置き換える。回数制限は動作側が判断する。
        std::optional<float> AirJumpVelocity;
        // false でも空中移動やジャンプは止めない。
        bool CanFallOffLedge = true;
        bool IsRailAlignRequested = false;
        // 指定時は重力の代わりにその速度を使う。0 は空中で高度を保つ。
        std::optional<float> VerticalVelocity;
        // 動作側が離地直後の地上ジャンプを許可した場合に指定する。
        bool CanJumpAfterLedge = false;
    };
    void Update(ObjectBase& object, const StageCollisionData& collision, MoveRequest request, float deltaTime);
    // 地形だけで補正量を制限する。入力速度・外力時間・着地イベントは更新しない。
    Vector3 ConstrainBodyPush(const Transform& transform, const StageCollisionData& collision, const Vector3& displacement) const;
    void SyncBodyPosition(ObjectBase& object, const StageCollisionData& collision);

    // ===== 終了 =====
    void StopLift();
    // 動作を中断しても、ジャンプと落下の上下速度は保持する。
    void ResetVerticalVelocity() { m_Velocity.y = 0.0f; }
    void StopHorizontalMovement()
    {
        m_Velocity.x = 0.0f;
        m_Velocity.z = 0.0f;
        m_SlopeSlideVelocity = Vector3::Zero;
    }

    // ===== 細部 =====
    bool IsLiftActive() const { return m_LiftElapsedSeconds < m_LiftSeconds; }
    bool IsKnockbackActive() const { return m_KnockbackRemaining > 0.0f; }
    // 今のノックバックの速度。残り時間に比例して弱まる移動側の計算と同じ。終了後はゼロ。
    Vector3 GetKnockbackVelocity() const
    {
        if (!IsKnockbackActive()) return Vector3::Zero;

        return m_KnockbackVelocity * (m_KnockbackRemaining / m_KnockbackSeconds);
    }
#if defined(_DEBUG)
    // shortcut: 稜線で止まる原因を調べる一時的な表示。原因が分かったら削除する。
    void MarkAsDebugTarget() const;
    static void DrawDebugWindow();
#endif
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
    // 2D の区域と軌道の制限（ApplyAreaMovementSettings の設定）。
    Vector3 ConstrainAreaDirection(const Vector3& direction) const;
    Vector3 GetRailPathDirection(const Vector3& position, float axisInput) const;
    Vector3 CalculateAreaRailCorrection(const Vector3& position, float deltaTime) const;

private:
    struct MovementStep;
    // この更新で軌道の経路に沿って進むか、その向きと速さ。
    struct RailMove
    {
        bool HasMovement = false;
        bool IsForward = false;
        float Speed = 0.0f;
    };
    // Update の手順。順に呼ぶ。
    void ApplyLiftOverride(MoveRequest& request, float deltaTime);
    void ApplyKnockbackOverride(MoveRequest& request) const;
    void ApplyLaunch(MovementStep& step, const MoveRequest& request, float deltaTime);
    RailMove FindRailMove(const Vector3& position, const Vector3& horizontalVelocity) const;
    void StepPhysics(MovementStep& step, const MoveRequest& request, const RailMove& railMove, bool isHovering, float stepSeconds);
    void CommitStep(ObjectBase& object, const MovementStep& step, float deltaTime);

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
    // 急斜面を滑る速さ。乗った時の落下の速さから、重力で上限まで加速する。
    float m_SteepSlideSpeed = 0.0f;
    bool m_HasLandedThisFrame = false;
    bool m_HasJumpedThisFrame = false;
    bool m_HasDoubleJumpedThisFrame = false;
    Vector3 m_JumpStartPosition{};
    bool m_IsPhysicsFrameAvailable = false;
};
