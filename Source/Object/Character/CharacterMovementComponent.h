#pragma once

#include <optional>
#include "Collision/CollisionGeometry.h"
#include "Collision/EnvironmentSurfaceQuery.h"
#include "Object/Character/AreaMovementSettings.h"
#include "Object/Character/CharacterWeight.h"

class Transform;
class ObjectBase;

/// キャラクターの重力・接地・地形との移動解算。入力・カメラ・アニメーションは扱わない。
/// 永続する位置は ObjectBase の Transform だけが持つ。
class CharacterMovementComponent final
{
public:
    /// 通常の移動で乗り越えられる段差の高さ。接触判定ではわずかな許容差を加える。
    static constexpr float kMaxStepHeight = 0.3f;
    /// これ以下の高さから歩いて降りた時は、落下も着地も演出しない（IsInSmallDrop）。落ち方そのものは変えない。
    static constexpr float kSmallDropHeight = 0.5f;
    /// cos(50度)。全種類の地面で共通の、歩ける最も急な面。これより急な面は乗れば滑り落ちる。
    static constexpr float kWalkableNormalY = 0.64278761f;
    struct Settings
    {
        // 調整値は各キャラクターの設定ファイルから設定する。
        float Gravity = 0.0f;
        float JumpVelocity = 0.0f;
        CharacterWeight Weight = CharacterWeight::None;
    };

    // ===== 準備 =====
    const Settings& GetSettings() const { return m_Settings; }
    bool SetSettings(const Settings& settings);
    void ApplyAreaMovementSettings(const AreaMovementSettings& settings) { m_AreaSettings = settings; }
    const AreaMovementSettings& GetAreaMovementSettings() const { return m_AreaSettings; }
    void SetLocalBounds(const BoundingBoxAABB& bounds) { m_LocalBounds = bounds; }

    // ===== 開始 =====
    /// 外力は入力速度より優先し、時間とともに減衰する。上下の速度は開始時に一度だけ適用する。
    void StartKnockback(const Vector3& velocity, float seconds);
    /// riseSeconds で height まで持ち上げ、その後 holdSeconds だけ同じ高さで浮いたままにする。
    void StartLift(float height, float riseSeconds, float holdSeconds = 0.0f);
    /// 今の高さから height まで弧を描いて跳ね上がり、seconds で元の高さへ戻る。その後は通常の重力で落ちる。静止はしない。
    void StartPopUp(float height, float seconds);
    /// 指定した変位だけ地形との接触を解きながら移動する。
    void StartPull(const Vector3& displacement, float seconds);
    void StopPull() { m_PullRemainingSeconds = 0.0f; }
    bool IsPullActive() const { return m_PullRemainingSeconds > 0.0f; }

    // ===== 毎フレーム =====
    /// 動作側がこの更新で求める移動。毎回作って Update に渡し、次の更新へは持ち越さない。指定しない項目は既定値のまま渡す。
    /// @note 浮かされている間（IsLiftActive）は全項目を上書きし、水平 0、ジャンプなし、上下は上昇曲線の速度にする。
    /// @note 引き寄せの間（IsPullActive）も全項目を上書きし、指定した変位の速度だけで動く。
    /// @note 外力の間（IsKnockbackActive）は、水平の要求と軌道の補正の代わりに外力の速度で動く。
    ///   IsJumpRequested・AirJumpVelocity・VerticalVelocity は無視し、CanFallOffLedge は true として扱う。
    struct MoveRequest
    {
        /// ワールド座標の水平速度（ワールド単位/秒）。Y は使わない。上下はジャンプ・重力・VerticalVelocity で決まる。
        /// 区域に軌道の経路点があるときは、向きと速さだけを使って経路に沿って進む。経路点が一つだけなら水平には動かない。
        Vector3 HorizontalVelocity{};
        /// 地上ジャンプの要求。Update の初めに、上昇中でも急斜面の上でもなければ、今の足元の上下わずかな範囲で歩ける床を探して接地を決める。
        /// そこで接地していれば、または CanJumpAfterLedge が true なら、上下速度を Settings::JumpVelocity に置き換える。
        /// 受け付けなかった要求は捨てる（先行入力は動作側が持つ）。
        bool IsJumpRequested = false;
        /// 空中ジャンプの初速（ワールド単位/秒、上向きが正）。初めの接地確認で空中と判定され、地上ジャンプも受け付けなかったときだけ、
        /// 正の有限値なら上下速度をこの値に置き換える。それ以外の値は無視する。回数制限は動作側が判断する。
        std::optional<float> AirJumpVelocity;
        /// false なら、小ステップの開始時に接地していて上下速度が 0 以下の間、進んだ先に歩ける床がない小ステップを元の位置へ戻す。
        bool CanFallOffLedge = true;
        /// true なら、区域の軌道へ戻す補正を水平速度に足す。経路点がある区域と、外力の間は効かない。
        bool IsRailAlignRequested = false;
        /// 指定時は重力で加速せず、空中の各小ステップで上下速度をこの値（ワールド単位/秒、上向きが正）にする。接地中の小ステップでは 0。
        /// ジャンプの初速も小ステップでこの値に置き換わるので、同時に指定すると跳ばない（HasJumpedThisFrame は true になる）。
        /// 0 は滞空。接地確認と上下の衝突解算を行わず、歩ける地面に足が埋まったときだけ押し上げて接地にする。
        /// 初めの接地確認も行わないため、地上ジャンプは CanJumpAfterLedge のときだけ受け付ける。
        /// 負の値は、急斜面を滑り落ちる速さの下向きの上限にも使う。非有限の値を渡すと Update は何もしない。
        std::optional<float> VerticalVelocity;
        /// true なら、初めの接地確認で空中でも IsJumpRequested を地上ジャンプとして受け付ける。崖から離れた直後の猶予などに使い、猶予の長さは動作側が管理する。
        bool CanJumpAfterLedge = false;
    };
    /// キャラクターのフレーム開始時に前回の着地位置を消す。同じフレームの複数の Update では位置を保持する。
    void BeginFrame() { m_LandingPositionThisFrame.reset(); }
    /// 移動要求を一フレーム分処理し、地形との接触を解いてワールド位置と接地状態を更新する。
    /// @param[in,out] object 動かすオブジェクト。ワールド位置とスケールを読み、結果を SetWorldPosition で書く（親があればローカルへ換算される）。
    /// @param[in] collision 地形。通常は CollisionSystem::CollectStageCollision() の結果を渡す。
    /// @param request この更新の要求。値渡しで、浮かされている間や外力の間は写しを上書きして使う。
    /// @param deltaTime 経過秒（各キャラクターの更新が受け取るゲーム時間）。0 以上の有限値。物理は最大 0.25 秒までを 1/120 秒以下の小ステップに分けて解き、
    ///   超えた分は捨てる。0 なら移動せず、今の位置で接地を確かめ直して Collider の同期に使える（初期化時など）。
    /// @note 手順：浮き上がり・外力による要求の上書き → 今の位置で接地確認（滞空時は省略） → 外力の打ち上げ（deltaTime > 0 のとき一度だけ）、
    ///   地上ジャンプ、空中ジャンプの順に初速を決める → 小ステップごとに水平 → 上下 → 崖際の停止 → 位置と状態の書き戻し。
    /// @note 更新後に読める結果：IsGrounded（歩ける面に接地。急斜面の上は false で IsOnSteepSlope が true）、GetVelocity、GetCapsule、
    ///   GetJumpStartPosition、HasJumpedThisFrame（空中ジャンプでも true）、HasDoubleJumpedThisFrame、
    ///   HasLandedThisFrame と GetLandingPositionThisFrame（このフレームで最初に空中から接地した位置。出生時の初回接地と小さな段差は除く）。
    /// @note ジャンプの結果は Update の最初に戻る。着地位置は次の BeginFrame まで保持する。
    ///   deltaTime、HorizontalVelocity の X・Z、VerticalVelocity のどれかが不正なら、ジャンプの結果だけ戻して他は何も変えない。
    void Update(ObjectBase& object, const StageCollisionData& collision, MoveRequest request, float deltaTime);
    /// 地形だけで補正量を制限する。入力速度・外力時間・着地イベントは更新しない。
    Vector3 ConstrainBodyPush(const Transform& transform, const StageCollisionData& collision, const Vector3& displacement) const;
    void SyncBodyPosition(ObjectBase& object, const StageCollisionData& collision);

    // ===== 終了 =====
    void StopLift();
    /// 上下速度を 0 にする。空中回避の開始時などに、直前の上昇や落下を止める。
    void ResetVerticalVelocity() { m_Velocity.y = 0.0f; }
    void StopHorizontalMovement()
    {
        m_Velocity.x = 0.0f;
        m_Velocity.z = 0.0f;
        m_SlopeSlideVelocity = Vector3::Zero;
    }
    /// 吹き飛び・持ち上げ・引き寄せと、残っている速度をすべて止める。演出で置き直すときに使う。
    void StopAllMovement()
    {
        StopLift();
        StopPull();
        StopHorizontalMovement();
        ResetVerticalVelocity();
        m_KnockbackRemaining = 0.0f;
        m_IsKnockbackLaunchPending = false;
    }

    // ===== 細部 =====
    bool IsLiftActive() const { return m_LiftElapsedSeconds < m_LiftSeconds; }
    bool IsKnockbackActive() const { return m_KnockbackRemaining > 0.0f; }
    /// 吹き飛び・持ち上げ・引き寄せのどれかで、動作の要求と関係なく動かされている間は true。動かし方を増やしたらここにも足す。
    bool IsForcedMoveActive() const { return IsKnockbackActive() || IsLiftActive() || IsPullActive(); }
    /// 今のノックバックの速度。残り時間に比例して弱まる移動側の計算と同じ。終了後はゼロ。
    Vector3 GetKnockbackVelocity() const
    {
        if (!IsKnockbackActive()) return Vector3::Zero;

        return m_KnockbackVelocity * (m_KnockbackRemaining / m_KnockbackSeconds);
    }
#if defined(_DEBUG)
    // shortcut: 稜線で止まる原因を調べる一時的な表示。原因が分かったら削除する。
    void MarkAsDebugTarget() const;
    /// isOpen は F3 の Windows メニューの開閉状態。窓の名前は ImGui_ToolLayout の kNames と同じにする。
    static void DrawDebugWindow(bool& isOpen);
#endif
    bool IsGrounded() const { return m_IsGrounded; }
    /// 歩けない急斜面の上にいる。通常の接地には数えず、空中ジャンプの条件は動作側が決める。
    bool IsOnSteepSlope() const { return m_IsOnSteepSlope; }
    /// 小さな段差から歩いて降りている途中。IsGrounded は false のままで、見た目だけを地上の動作に保つために使う。
    bool IsInSmallDrop() const { return m_IsInSmallDrop; }
    bool HasLandedThisFrame() const { return m_LandingPositionThisFrame.has_value(); }
    const std::optional<Vector3>& GetLandingPositionThisFrame() const { return m_LandingPositionThisFrame; }
    bool HasJumpedThisFrame() const { return m_HasJumpedThisFrame; }
    bool HasDoubleJumpedThisFrame() const { return m_HasDoubleJumpedThisFrame; }
    /// 最後にジャンプを開始した足元の位置。二段ジャンプの演出に使う。
    const Vector3& GetJumpStartPosition() const { return m_JumpStartPosition; }
    /// 衝突で制限された動作・重力・斜面滑りの速度。接地補正の位置差は含めない。
    Vector3 GetVelocity() const { return m_Velocity + m_SlopeSlideVelocity; }
    const BoundingCapsule& GetCapsule() const { return m_Capsule; }
    /// Y を除く。経路点がない横移動や軌道移動では、設定した軸の正方向・逆方向のどちらかにそろえる。
    Vector3 ConstrainAreaDirection(const Vector3& direction) const;
    Vector3 GetRailPathDirection(const Vector3& position, float axisInput) const;
    /// 経路上で水平に最も近い点（Y は 0）。経路点が二つ未満なら空。
    std::optional<Vector3> FindRailPathPoint(const Vector3& position) const;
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
    float GetLiftOffset(float elapsedSeconds) const;
    void ApplyLiftOverride(MoveRequest& request, float deltaTime);
    void ApplyKnockbackOverride(MoveRequest& request) const;
    void ApplyLaunch(MovementStep& step, const MoveRequest& request, float deltaTime);
    RailMove FindRailMove(const Vector3& position, const Vector3& horizontalVelocity) const;
    void StepPhysics(MovementStep& step, const MoveRequest& request, const RailMove& railMove, bool isPulling, bool isHovering, float stepSeconds);
    void UpdateSmallDrop(const MovementStep& step, const MoveRequest& request, float startFootY);
    void ResetSmallDrop();
    void CommitStep(ObjectBase& object, const MovementStep& step, float deltaTime);

    Settings m_Settings{};
    float m_LiftHeight = 0.0f;
    // 上昇にかける秒数。m_LiftSeconds は上昇と静止を合わせた全体の秒数。
    float m_LiftRiseSeconds = 0.0f;
    float m_LiftSeconds = 0.0f;
    float m_LiftElapsedSeconds = 0.0f;
    // true は StartPopUp の弧、false は StartLift の上昇と静止。
    bool m_IsLiftPopUp = false;
    AreaMovementSettings m_AreaSettings{};
    Vector3 m_KnockbackVelocity{};
    float m_KnockbackSeconds = 0.0f;
    float m_KnockbackRemaining = 0.0f;
    Vector3 m_PullVelocity{};
    float m_PullRemainingSeconds = 0.0f;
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
    std::optional<Vector3> m_LandingPositionThisFrame;
    // 跳ばずに足場を離れた時の足の高さ。kSmallDropHeight より深く落ちるまで値を持つ。
    std::optional<float> m_DropStartY;
    // 離れた時に、真下の kSmallDropHeight 以内に歩ける床があった。
    bool m_IsInSmallDrop = false;
    bool m_HasJumpedThisFrame = false;
    bool m_HasDoubleJumpedThisFrame = false;
    Vector3 m_JumpStartPosition{};
    bool m_IsPhysicsFrameAvailable = false;
    // 問い合わせを速くするための写しで、移動の結果には影響しない。
    mutable EnvironmentSurfaceQuery::NearbyTerrain m_NearbyTerrain;
};
