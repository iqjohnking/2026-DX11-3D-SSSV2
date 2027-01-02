#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include "Audio/AudioSource.h"
#include "Collision/CollisionGeometry.h"
#include <optional>
#include <utility>
#include <vector>
#include <SimpleMath.h>
#include "Object/Character/ActionHint.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Animation/LucianAnimationTransitions.h"
#include <span>

class LucianCharacter;
struct StageCollisionData;

/// Lucian 専用のAction規則・先行入力・実行状態を所有する。
class LucianActionController final
{
public:
    using ActionState = LucianActionState;
    enum class StartResult { Rejected, NotImplemented, Started };
    /// 一フレームの操作入力。押した瞬間と押し続けている状態は別に渡す。
    struct Input
    {
        DirectX::SimpleMath::Vector3 Direction{};
        bool IsWalkRequested = false;
        bool IsDashHeld = false;
        bool IsDashPressed = false;
        bool IsJumpPressed = false;
        /// ジャンプ入力を押している間 true。空中で子機を掴む条件と、掴み続ける判定に使う。
        bool IsJumpHeld = false;
        bool IsLightAttackPressed = false;
        bool IsHeavyAttackPressed = false;
        /// 弱攻撃入力を押している間 true。長押しで次の動作へ移る規則に使う。
        bool IsLightAttackHeld = false;
        bool IsHeavyAttackHeld = false;
        /// ガード入力を押している間 true。離すとガードを解く。
        bool IsGuardHeld = false;
        /// 子機の特殊射撃を押した瞬間だけ true。
        bool IsPodProgramPressed = false;
    };

    /// このフレームに発生した動作イベント。ジャスト回避の成功もここに記録する。
    struct Event
    {
        // イベントが起きたときのAction状態とPhase。
        ActionState ActiveActionState;
        LucianPhase Phase;
        std::string Name;
    };
    /// 当フレームの粒子エフェクト要求。PhaseSerial が 0 ならAction全体に属する。
    struct EffectStart
    {
        std::string EffectName;
        DirectX::SimpleMath::Vector3 Offset{};
        std::uint64_t ActionSerial = 0;
        std::uint64_t PhaseSerial = 0;
        LucianEffectAttach Attach = LucianEffectAttach::Character;
        float LingerSeconds = 0.0f;
    };
    // ===== 準備 =====
    explicit LucianActionController(LucianCharacter& character) : m_Character(character) {}
    ~LucianActionController();

    // ===== 開始 =====
    /// 今すぐ開始できる動作を要求する。先行入力には保存しない。自爆は操作可能なら NotImplemented を返す。
    StartResult TryStart(ActionState actionState, const DirectX::SimpleMath::Vector3& direction);
    /// 衝突通知でジャスト回避の成功を記録し、すぐにスローを始める。
    /// イベントは次の BeginFrame で消去し、動作を切り替える要求は HandleInput で処理する。
    /// attackerId はジャスト回避した攻撃の持ち主。弾のように分からないときは 0。
    void NotifyJustEvade(std::uint64_t attackerId);
    /// ジャストパリィに成功した時に呼ぶ。すぐにスローを始め（続けて弾いた分は chainSeconds まで延ばし）、次の HandleInput で待機へ移る。
    /// 運鏡は isFirst の成功だけが始める。続けて弾いた分では映す敵を変えない。
    void NotifyJustParry(std::uint64_t enemyId, bool isFirst);

    // ===== 毎フレーム =====
    void BeginFrame()
    {
        m_TriggeredEvents.clear();
        m_StartedEffects.clear();
        m_MoveTurnRadiansThisFrame = 0.0f;
    }
    /// ジャスト回避・ジャストパリィのスロー。実時間で数え、待機 Phase の長さと世界の時間倍率に使う。
    void UpdateSlowMotion(float realDeltaTime)
    {
        m_SlowMotionRemainingSeconds = std::max(0.0f, m_SlowMotionRemainingSeconds - realDeltaTime);
    }
    /// 入力と接続規則から、動作の開始や先行入力を処理する。
    /// 子機やロックオンの操作は呼び出し元がこの処理と Update の間で行う。
    void HandleInput(const Input& input, float gameDeltaTime, float realDeltaTime);
    void Update(const Input& input, const StageCollisionData& stageCollision, float deltaTime);

    // ===== 終了 =====
    /// 外部がActionを差し替える前（編集の適用・Animationプレビュー・勝利演出）に、Actionと移動の意図を捨てて水平移動を止める。
    void CancelActionAndStopMovement();
    /// 保存中の先行入力を捨てる。
    void ClearBufferedAction();
    void StopSlowMotion() { m_SlowMotionRemainingSeconds = 0.0f; }
    void ResetCombatIdleTime() { m_CombatIdleSeconds = 0.0f; }
    /// 行動を中断する被弾を受けたとき、実行中の動作と先行表示を中断して通常状態へ戻す。
    void OnKnockback();
    void OnDeath();

    // ===== 細部 =====
    std::span<const Event> GetTriggeredEvents() const { return m_TriggeredEvents; }
    bool IsWarpSlashActive() const { return m_IsWarpSlashActive; }
    bool IsSlowMotionActive() const { return m_SlowMotionRemainingSeconds > 0.0f; }
    /// スロー中の世界の時間倍率。スロー中でなければ 1。
    float GetSlowMotionTimeScale() const { return IsSlowMotionActive() ? m_SlowMotionTimeScale : 1.0f; }
    /// ガード中か。ジャストパリィに成功し、次の更新で待機へ移るまでの間も含む。
    bool IsGuarding() const { return m_ActionState == ActionState::Guard; }
    /// ガードを始めてからジャストパリィの受付秒数の間か。この間は無敵で、ジャスト回避と同じ判定に攻撃が触れるとジャストパリィになる。
    bool IsJustParryWindowOpen() const;
    /// 防いだ攻撃の来た方へ、すぐに向き直る。attackDirection は攻撃が進む向き（ワールド座標）。
    void FaceGuardedAttack(const DirectX::SimpleMath::Vector3& attackDirection);
    /// 弾いた攻撃の来た方へ向き直る。同時に弾いた分は、スローの間に一つずつ順に向く。
    void FaceParriedAttack(const DirectX::SimpleMath::Vector3& attackDirection);
    /// ジャストパリィに成功した後の待機と反撃の間か。この間は無敵。
    bool IsParryProtected() const { return m_ActionState == ActionState::JustParry || m_ActionState == ActionState::ParryCounter; }
    std::span<const EffectStart> GetStartedEffects() const { return m_StartedEffects; }
    /// Actionのイベントを終えるたびに変わる番号。Action全体に属する循環エフェクトは、この番号が変わったら止める。
    std::uint64_t GetActionEventSerial() const { return m_ActionEventSerial; }
    /// 段階の切替や動作の終了を検知する番号。段階に属する循環エフェクトは、設定された余韻の後に止める。
    std::uint64_t GetPhaseSerial() const { return m_PhaseSerial; }

    ActionState GetActionState() const { return m_ActionState; }
    float GetMoveTurnRadiansThisFrame() const { return m_MoveTurnRadiansThisFrame; }
    /// 地上・空中の前後ダッシュ中、現在の段階の経過時間が MinDurationSeconds 未満なら true。
    /// この間は受撃判定を閉じる。この間はジャスト回避の判定も有効にできる。
    bool IsDashInvincible() const;
    /// 敵の攻撃がダッシュの出発位置に届くかを判定するため、移動前のワールド座標の受撃カプセルを返す。記録がなければ空。
    const std::optional<BoundingCapsule>& GetDashStartCapsule() const { return m_DashStartCapsule; }
    // 溜めきった重攻撃を放した後、構えのまま敵へ詰め寄っている間か。この間も無敵。
    bool IsHeavyRushing() const { return m_IsHeavyRushing && m_ActionState == ActionState::HeavyAttack && m_ActionPhase == ActionPhase::Charge; }
    bool HasRunIntent() const { return m_HasRunIntent; }
    /// 当てた敵を浮かせる切り上げ（地上に残る版・一緒に浮く版）の途中か。
    bool IsLaunchAttackActive() const { return IsLaunchAttack(m_ActionState); }
    /// 子機の光線（地上・空中）を構え始めてから、構えを解き終えるまでの間か。
    bool IsDroneBeamActive() const { return IsDroneBeam(m_ActionState); }
    /// 子機を左手の前に構えている間か。構えを解く段階は含まない。
    bool IsDroneBeamAiming() const { return IsDroneBeamActive() && m_ActionPhase != ActionPhase::Recovery; }
    /// 引き絞りの経過秒数と全体の秒数。引き絞った後、構えを解くまでは経過が全体と等しい。構えていなければ nullopt。
    std::optional<std::pair<float, float>> GetDroneBeamChargeSeconds() const;
    /// 子機の光線を次に使えるまでの残り秒数。0 なら使える。
    float GetDroneBeamCooldownRemainingSeconds() const { return m_DroneBeamCooldownRemainingSeconds; }
    /// 現在のActionが与える攻撃。溜めたActionは、放した時点の溜め段階の攻撃を返す。設定がなければ nullptr。
    const AttackSettings* GetActiveAttack() const;
    /// 正式開始ごとに変わる番号。Phaseの切替では変わらないため、命中の重複除外に使う。
    std::uint64_t GetActionInstanceId() const { return m_ActionInstanceId; }
    /// 今のActionに、まだ開いていない攻撃判定が残っているか。false なら今の命中が最後の一撃。
    bool HasRemainingHitbox() const;
    /// 前の段階の時間も含めた動作全体の進度（0～1）。全体の長さが確定しない場合は nullopt。
    std::optional<float> GetActionRatio() const;
    std::optional<float> GetTotalActionSeconds() const;
    /// 現在のPhaseが終わるまでの残り秒数（放して短くなったダッシュも実際の終わりで数える）。終わりが決まらないPhaseは nullopt。
    std::optional<float> GetSecondsUntilPhaseEnd() const;
    /// 操作判定を読むだけで、入力・時間・回数を消費しない。outHints は毎回作り直す。
    void GetActionHints(const Input& input, std::vector<ActionHint>& outHints) const;
    /// 子機などが追従するヨー角。空中攻撃中は開始時の向き、回転攻撃中は進行方向（方向がなければ開始時の向き）。ほかの動作では現在の向き。
    float GetFollowYaw() const;
    DirectX::SimpleMath::Matrix GetSpinAttackLeanWorld(DirectX::SimpleMath::Matrix world) const;
    // 状態の分類はすべて LucianActionTable::kActionStates の一行で決める。ここで状態を列挙しない。
    // 攻撃Actionか。攻撃判定（HitboxOn）はこのActionの揮刀中だけ開く。
    static bool IsAttack(ActionState actionState)
    {
        return LucianActionTable::GetActionStateEntry(actionState).AttackShape != LucianActionTable::LucianAttackShape::None;
    }

private:
    // Actionの中のPhase。A／B は揮刀と収刀、空中重攻撃は上昇・待機・落下・着地。
    using ActionPhase = LucianPhase;
    // 次のAnimationと、その再生設定を一組で渡す。PhaseSettings は呼び出し中だけ借用する。
    struct EarlyTransitionTarget
    {
        std::optional<LucianAnimationState> Animation;
        const LucianActionPhaseSettings* PhaseSettings = nullptr;
    };
    // 先行入力は一つだけ。受付条件を満たす後の入力が、前の入力を方向と有効時間ごと置き換える。
    // 範囲が開いたかを開始時に確かめ直すため、保存した規則ごと持つ。
    struct BufferedAction
    {
        LucianTransitionRule Rule;
        DirectX::SimpleMath::Vector3 Direction;
        // ゲーム時間の有効期限。Animationの速度とは独立。
        float RemainingSeconds = 0.0f;
    };
    struct MovementInput
    {
        DirectX::SimpleMath::Vector3 Direction;
        bool HasMoveInput;
        bool IsWalkRequested;
        bool IsRunRequested;
        bool IsJumpRequested;
    };
    // 各Actionの移動（Move…）に渡す、この更新の材料と結果。
    struct MoveStep
    {
        const StageCollisionData& StageCollision;
        const MovementInput& Input;
        float DeltaTime = 0.0f;
        // 地上攻撃の再生位置から求めた前進の速さ。
        float AttackMoveSpeed = 0.0f;
        // 素材の Hips の今回の動き（地上だけ）。走行転向が Actor の移動と向きにする。
        DirectX::SimpleMath::Vector3 RootMotionTranslation{};
        float RootMotionYaw = 0.0f;
        // 地上Actionが決める水平速度とレールへの補正。空中Actionは自身で移動を終えるため使わない。
        DirectX::SimpleMath::Vector3 Velocity{};
        bool IsRailAlignRequested = false;
    };
    // 排他的なActionが持つ毎フレームの処理。LucianActionController::Update が決めた順で、現在のActionの処理を呼ぶ。
    // 開始（Begin…）は接続規則が BeginAction から呼ぶため、この表には含めない。
    // Update：接続規則を試した後の、Phaseの進行と終了。
    // Move：移動。地上Actionは水平速度を決め、空中Actionは自身で移動する。
    // CheckGround：移動の後の接地の確認。Actionが続くなら true、終えたら false（この更新のうちに通常状態へ移る）。
    // SelectEarlyTransition：終了先の先行表示。予告しないActionは持たない。
    // 排他でない状態（通常移動・跳躍・着地）は持たず、通常移動の処理が扱う。
    struct ActionHooks
    {
        ActionState State;
        void (LucianActionController::*Update)(const Input& input) = nullptr;
        void (LucianActionController::*Move)(MoveStep& step) = nullptr;
        bool (LucianActionController::*CheckGround)(const MovementInput& movementInput) = nullptr;
        void (LucianActionController::*SelectEarlyTransition)(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const = nullptr;
    };
    enum class LiftedEnemies { Release, Keep };

    // ===== 細部（LucianActionController.cpp）=====
    // seconds は実時間。
    void StartSlowMotion(float seconds, float timeScale);
    // まだActionへ移っていない、ジャスト回避・ジャストパリィの成功の知らせを取り消す。
    void CancelSuccessRequests();
    // ----- 接続規則（assets/settings/lucian.json の transitions／freeTransitions） -----
    bool CanHandleActionInput(const DirectX::SimpleMath::Vector3& direction) const;
    const std::vector<LucianTransitionRule>& GetCurrentTransitionRules() const;
    // 規則を試す（開始・先行入力の保存）。どちらかをしたら true。
    bool TryTransition(const LucianTransitionRule& rule, std::size_t ruleIndex, const Input& input);
    bool IsTransitionInputActive(const LucianTransitionRule& rule, const Input& input) const;
    bool IsTransitionConditionMet(const LucianTransitionRule& rule, const DirectX::SimpleMath::Vector3& direction) const;
    bool IsTransitionHoldSatisfied(const LucianTransitionRule& rule, std::size_t ruleIndex) const;
    // 規則の時間範囲が開くまでのゲーム時間。0 は今すぐ、nullopt は範囲を過ぎたか届かない。
    std::optional<float> GetSecondsUntilTransitionOpens(const LucianTransitionRule& rule) const;
    std::optional<float> GetSecondsUntilWindowOpens(const LucianActionWindowSettings& window) const;
    // 移り先のActionが自身で持つ開始条件。時間の範囲・入力・接地などは規則が確かめる。
    bool CanStartAction(ActionState targetState, const DirectX::SimpleMath::Vector3& direction) const;
    void UpdateTransitionHoldSeconds(const Input& input, float deltaTime);

    // ----- Actionの開始。BeginAction は開始条件を確認済みのActionだけを受け取る -----
    bool BeginAction(ActionState actionState, const DirectX::SimpleMath::Vector3& direction);
    bool BeginActionAnimation(ActionState actionState, bool canRestartAnimation = true);
    AnimationTransitionSettings MakeAnimationTransition(LucianAnimationState targetAnimation, const LucianActionPhaseSettings* phase) const;
    void InitializeActionState(ActionState actionState);
    void StartDashCooldown();
    void ResetForActionStart();

    // ----- 毎フレームの進行 -----
    void UpdateHoldRelease(const Input& input);
    // 現在のActionを一回分進める。先行入力の開始、離地などによる中断、押し続けの規則、各ActionのPhase進行と終了を順に行う。
    void UpdateCurrentAction(const Input& input);
    bool TryConsumeBufferedAction();
    static const ActionHooks& GetActionHooks(ActionState actionState);
    // 地上Actionの接地の確認。空中へ出たら終える。
    bool CheckGroundForGroundAction(const MovementInput& movementInput);
    MovementInput MakeMovementInput(const Input& input) const;
    void UpdateEarlyTransition(const Input& input);
    bool SelectHeldRuleEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;

    // ----- Phaseの進行と終了 -----
    bool IsPhaseFinished() const;
    bool EnterPhase(std::size_t phaseIndex);
    std::optional<std::size_t> FindReleasedChargeLevel(const LucianActionSettings& settings) const;
    void EndCurrentAction(LiftedEnemies liftedEnemies);
    void FinishAction(bool isKeepingRunCameraShot = false, LiftedEnemies liftedEnemies = LiftedEnemies::Release);

    // ----- 状態と時間の問い合わせ -----
    const LucianActionSettings* GetCurrentActionSettings() const;
    const LucianActionPhaseSettings* GetCurrentPhaseSettings() const;
    // 現在のActionの攻撃・判定・冷却を持つ設定。空中の光線と、浮き上がる切り上げは地上版の設定を使う。設定がなければ nullptr。
    const LucianActionSettings* FindAttackSettings() const;
    // 攻撃の収刀以外の段階でだけ、FindAttackSettings を返す。
    const LucianActionSettings* GetAttackPhaseActionSettings() const;
    // Actionの最初のPhaseのAnimation。設定がなければ Count。
    LucianAnimationState GetFirstPhaseAnimation(ActionState actionState) const;
    // 現在のPhaseのAnimation・経過秒数・長さ。Phaseの設定がなければ Count または 0。
    LucianAnimationState GetCurrentPhaseAnimation() const;
    float GetCurrentPhaseElapsedSeconds() const;
    float GetCurrentPhaseDurationSeconds() const;
    float GetPhaseDurationSeconds(const LucianActionPhaseSettings& phase) const;

    // ===== Actionのイベント（LucianAction_AnimationEvents.cpp）=====
    std::optional<float> GetEventPhaseSeconds(const LucianActionEventDefinition& event) const;
    void BeginActionEvents(bool isActionStart, bool isKeepingRunCameraShot = false);
    void DispatchActionEvents(float previousPhaseSeconds);
    void EmitActionEvent(const LucianActionEventDefinition& event);
    void EndActionEvents(bool isKeepingRunCameraShot = false);
    void StopEventSounds(bool isStoppingAllSounds);

    // 通常移動・跳躍・着地（LucianAction_Locomotion.cpp）。排他でない状態の移動と状態選択。
    bool BeginLocomotionAction(ActionState actionState);
    bool BeginCombatIdle();
    bool BeginJumpStart();
    bool BeginDoubleJump();
    bool BeginRun();
    LucianAnimationState GetGroundAnimation(const Input& input) const;
    void SelectLocomotionEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;
    void ApplyMovement(
        float deltaTime,
        const StageCollisionData& stageCollision,
        const MovementInput& movementInput,
        float attackMoveSpeed);
    bool UpdateLocomotionState(float deltaTime, const MovementInput& movementInput);
    void PrepareRunToStop(LucianAnimationState currentAnimation, const LucianActionPhaseSettings* nextPhaseSettings);
    DirectX::SimpleMath::Vector3 UpdateMoveInputVelocity(const MovementInput& movementInput,
        const LucianActionSettings& groundSpeed, float speed, bool isAxisConstrained, float deltaTime);
    void ResetAirAbilitiesIfGrounded();

    // ===== 各Action（同名の LucianAction_*.cpp）=====
    // 開始（Begin…）、毎フレームの処理（Update・Move・CheckGround・Select…EarlyTransition）、細部の順に並べる。

    // 走行転向（LucianAction_RunTurn.cpp）。
    bool BeginRunTurn();
    void UpdateRunTurn(const Input& input);
    void MoveRunTurn(MoveStep& step);
    bool CanStartRunTurn(const DirectX::SimpleMath::Vector3& direction) const;
    // Root Motion の旋回をキャラクターへ適用し、平行移動を水平速度として返す。走行転向と止まる演出が使う。
    DirectX::SimpleMath::Vector3 UpdateRootMotionRotationAndVelocity(
        const DirectX::SimpleMath::Vector3& translation,
        float yaw,
        float deltaTime);
    void RebaseRunTurnBlend(const DirectX::SimpleMath::Matrix& worldBeforeMovement);

    // 地上ダッシュと、空中ダッシュの前後共通の移動・接地（LucianAction_Dash.cpp）。
    bool BeginDashForward(const DirectX::SimpleMath::Vector3& direction);
    bool BeginDashBackward(const DirectX::SimpleMath::Vector3& direction);
    void UpdateDash(const Input& input);
    void MoveDash(MoveStep& step);
    void SelectDashEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;
    void MoveAirDash(MoveStep& step);
    bool CheckGroundAirDash(const MovementInput& movementInput);
    void EnterDash(const DirectX::SimpleMath::Vector3& direction);
    DirectX::SimpleMath::Vector3 UpdateDashVelocity(float deltaTime, const MovementInput& movementInput);
    void UpdateDashLength(const Input& input);
    bool CanContinueDashAsRun(const DirectX::SimpleMath::Vector3& direction) const;
    // 方向を放して終わる前方ダッシュは、止まる演出へ受け渡す。反推で止めたときと後方ダッシュは待機へ戻す。
    bool CanStopDashWithRunToStop(const DirectX::SimpleMath::Vector3& direction) const;

    // 空中ダッシュ（LucianAction_AirDashForward.cpp／LucianAction_AirDashBackward.cpp）。
    bool BeginAirDashForward(const DirectX::SimpleMath::Vector3& direction);
    bool BeginAirDashBackward(const DirectX::SimpleMath::Vector3& direction);
    void UpdateAirDashForward(const Input& input);
    void UpdateAirDashBackward(const Input& input);

    // ジャスト回避と反撃（LucianAction_JustEvade.cpp／LucianAction_JustEvadeAttack.cpp）。
    bool BeginJustEvade();
    void FaceJustEvadeTarget();
    bool BeginJustEvadeAttack();
    bool BeginAirJustEvadeAttack();
    void UpdateAirJustEvadeAttack(const Input& input);
    void MoveAirJustEvadeAttack(MoveStep& step);
    bool CheckGroundJustEvade(const MovementInput& movementInput);
    void UpdateJustEvade(const Input& input);
    void MoveJustEvade(MoveStep& step);
    void SelectJustEvadeEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;
    void UpdateJustEvadeAttack(const Input& input);
    void MoveJustEvadeAttack(MoveStep& step);
    bool CheckGroundJustEvadeAttack(const MovementInput& movementInput);
    void SelectJustEvadeAttackEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;
    void EndJustEvadeAttack(LiftedEnemies liftedEnemies);

    // ジャスト回避から姿を消して敵の手前へ移る反撃（LucianAction_JustEvadeWarp.cpp）。
    bool BeginJustEvadeWarp();
    bool BeginJustEvadeWarpAttack();
    void UpdateJustEvadeWarp(const Input& input);
    void MoveJustEvadeWarp(MoveStep& step);
    void EndJustEvadeWarp();

    // 地上の連段（LucianAction_AttackA.cpp／B／C）。移動は攻撃共用の MoveSwordAttack。
    bool BeginAttackA(const DirectX::SimpleMath::Vector3& direction);
    bool BeginAttackB(const DirectX::SimpleMath::Vector3& direction);
    bool BeginAttackC(const DirectX::SimpleMath::Vector3& direction);
    void UpdateAttackA(const Input& input);
    void SelectAttackARecoveryEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;
    void UpdateAttackB(const Input& input);
    void SelectAttackBRecoveryEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;
    void UpdateAttackC(const Input& input);

    // 重攻撃と溜めきった詰め寄り（LucianAction_HeavyAttack.cpp）。
    bool BeginHeavyAttack(const DirectX::SimpleMath::Vector3& direction);
    bool BeginHeavyRush(const DirectX::SimpleMath::Vector3& moveDirection);
    void UpdateHeavyAttack(const Input& input);
    void MoveHeavyAttack(MoveStep& step);
    bool IsHeavyRushArrived() const;
    DirectX::SimpleMath::Vector3 UpdateHeavyRushVelocity(float deltaTime);

    // 空中重攻撃（LucianAction_AirHeavyAttack.cpp）。Phase は接地で進むため、Update を持たず CheckGround が進める。
    bool BeginAirHeavyAttack(const DirectX::SimpleMath::Vector3& direction);
    void MoveAirHeavyAttack(MoveStep& step);
    bool CheckGroundAirHeavyAttack(const MovementInput& movementInput);
    void SelectAirHeavyAttackExitEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;
    LucianAnimationState GetAirHeavyAttackExitAnimation() const;

    // 空中攻撃（LucianAction_AirAttack.cpp）。
    bool BeginAirAttack(ActionState actionState, const DirectX::SimpleMath::Vector3& direction);
    void UpdateAirAttack(const Input& input);
    void MoveAirAttack(MoveStep& step);
    bool CheckGroundAirAttack(const MovementInput& movementInput);

    // 回転攻撃（LucianAction_SpinAttack.cpp）。
    bool BeginSpinAttack(const DirectX::SimpleMath::Vector3& direction);
    void UpdateSpinAttack(const Input& input);
    void MoveSpinAttack(MoveStep& step);

    // 切り上げ（LucianAction_LaunchAttack.cpp）。地上版の移動は MoveSwordAttack を使う。
    bool BeginLaunchAttack(const DirectX::SimpleMath::Vector3& direction);
    void UpdateLaunchAttack(const Input& input);
    bool BeginLaunchRiseAttack();
    void UpdateLaunchRiseAttack(const Input& input);
    void MoveLaunchRiseAttack(MoveStep& step);

    // 叩きつけ（LucianAction_SlamAttack.cpp）。移動は MoveSwordAttack を使う。
    bool BeginSlamAttack(const DirectX::SimpleMath::Vector3& direction);
    void UpdateSlamAttack(const Input& input);

    // ガード（LucianAction_Guard.cpp）。
    bool BeginGuard();
    void UpdateGuard(const Input& input);
    void MoveGuard(MoveStep& step);
    // 終わる時機が入力で決まるガードと、敵次第のジャストパリィは、終了先を予告しない。
    void SelectGuardEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const;

    // ジャストパリィに成功した後の待機（LucianAction_JustParry.cpp）。
    bool BeginJustParry();
    void UpdateJustParry(const Input& input);
    void UpdateParryTurns(float realDeltaTime);
    void MoveJustParry(MoveStep& step);

    // ジャストパリィからの反撃（LucianAction_ParryCounter.cpp）。
    bool BeginParryCounter();
    void UpdateParryCounter(const Input& input);
    void MoveParryCounter(MoveStep& step);

    // 子機を掴む（LucianAction_DroneHold.cpp）。
    bool BeginDroneHold();
    void UpdateDroneHold(const Input& input);
    void MoveDroneHold(MoveStep& step);
    bool CheckGroundDroneHold(const MovementInput& movementInput);

    // 子機の光線（LucianAction_DroneBeam.cpp）。
    bool BeginDroneBeam(ActionState actionState, const DirectX::SimpleMath::Vector3& direction);
    void UpdateDroneBeam(const Input& input);
    void MoveDroneBeam(MoveStep& step);
    void MoveAirDroneBeam(MoveStep& step);
    bool CheckGroundAirDroneBeam(const MovementInput& movementInput);
    // 引き絞っている間、狙う相手へ体を向ける。
    void TurnToDroneBeamTarget(float deltaTime);

    // 攻撃共用の移動・計算と刀の準備（LucianAction_AttackCommon.cpp）。
    // 揮刀中は接続時の旋回と前進、収刀中は止まる。連段・重攻撃が使う。
    void MoveSwordAttack(MoveStep& step);
    void EnterSwordAttack(const DirectX::SimpleMath::Vector3& direction);
    // 接続時の旋回を進め、前進の水平速度を返す。
    DirectX::SimpleMath::Vector3 UpdateAttackTurnAndVelocity(float speed, float deltaTime);
    static float GetAttackDistanceAt(float clipRatio, const LucianActionPhaseSettings& phase);
    float GetDashAttackDistanceAt(float clipRatio, const LucianActionPhaseSettings& phase) const;
    void ApplySpinRotation(bool isEased = false);
    void FaceSpinExit(const DirectX::SimpleMath::Vector3& moveDirection);

    // ===== 状態・条件の判定 =====
    static bool HasDirection(const DirectX::SimpleMath::Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }
    static bool IsGroundDash(ActionState actionState) { return actionState == ActionState::DashForward || actionState == ActionState::DashBackward; }
    static bool IsDash(ActionState actionState) { return actionState == ActionState::DashForward || actionState == ActionState::DashBackward || actionState == ActionState::AirDashForward || actionState == ActionState::AirDashBackward; }
    static bool IsAirLightAttack(ActionState actionState) { return actionState == ActionState::AirAttack || actionState == ActionState::AirAttackB || actionState == ActionState::AirAttackC; }
    static bool IsDroneBeam(ActionState actionState) { return actionState == ActionState::DroneBeam || actionState == ActionState::AirDroneBeam; }
    static bool IsLaunchAttack(ActionState actionState) { return actionState == ActionState::LaunchAttack || actionState == ActionState::LaunchRiseAttack; }
    static bool IsHeavyAttack(ActionState actionState) { return actionState == ActionState::HeavyAttack || actionState == ActionState::AirHeavyAttack; }
    // 空中で始まり、接地でPhaseが進むAction。地上Actionの「空中へ出たら終える」規則を受けない。
    static bool IsAirAction(ActionState actionState) { return LucianActionTable::GetActionStateEntry(actionState).IsAirAction; }
    // 終了を自身で決めるAction。通常移動の状態選択に上書きされない。
    static bool IsExclusive(ActionState actionState) { return LucianActionTable::GetActionStateEntry(actionState).IsExclusive; }
    bool IsInRecovery() const { return m_ActionPhase == ActionPhase::Recovery; }
    // 攻撃Actionの、収刀以外のPhaseにいるか（溜め・空中重攻撃の上昇～着地も含む）。
    // 攻撃判定・前進・旋回の対象。連段受付は収刀中も全体進度で判定する。
    bool IsInNonRecoveryAttackPhase() const { return IsAttack(m_ActionState) && !IsInRecovery(); }
    // 押し続けで成り立つ入力か。押した瞬間の入力と違い、毎フレーム試し直す。
    static bool IsHeldTransitionInput(LucianTransitionInput transitionInput)
    {
        return transitionInput == LucianTransitionInput::LightAttackHeld || transitionInput == LucianTransitionInput::HeavyAttackHeld ||
            transitionInput == LucianTransitionInput::JumpHeld || transitionInput == LucianTransitionInput::GuardHeld ||
            transitionInput == LucianTransitionInput::Move;
    }
    // Hold Phaseの入力を押し続けているか（LucianAction_HeavyAttack.cpp）。
    bool IsHoldInputHeld(const Input& input) const;

    // キャラクターと同じ寿命のメンバー。資源・物理・装備の所有権は移さない。
    LucianCharacter& m_Character;
    ActionState m_ActionState = ActionState::Locomotion;
    ActionPhase m_ActionPhase = ActionPhase::Main;
    std::uint64_t m_ActionInstanceId = 0;
    // Hold Phaseでボタンを放した時点の段階内の秒数。放すまでは nullopt。終了判定と溜め段階の決定に使う。
    std::optional<float> m_HoldReleaseSeconds;
    // Hold Phaseを放した時点で決まる溜め段階。nullopt はActionの基本の攻撃。
    std::optional<std::size_t> m_ChargeLevelIndex;
    std::optional<BufferedAction> m_BufferedAction;
    std::vector<Event> m_TriggeredEvents;
    std::vector<EffectStart> m_StartedEffects;
    std::uint64_t m_PhaseSerial = 0;
    std::uint64_t m_ActionEventSerial = 0;
    bool m_IsActionEventActive = false;
    // 実行開始時の予定を保持する。編集中の値で発行済みイベントを再評価しない。
    std::vector<LucianActionEventDefinition> m_EventDefinitions;
    std::vector<bool> m_EventFired;
    std::vector<std::pair<LucianPhase, float>> m_EventPhaseDurations;
    struct EventSound
    {
        std::unique_ptr<AudioSource> Source;
        // true は Phase に属し、Phase の切替時に停止する。
        // false は Action 全体に属し、Action の終了時に停止する。
        // 停止処理は LucianAction_AnimationEvents.cpp の StopEventSounds() で行う。
        bool IsPhaseOwned = false;
    };
    std::vector<EventSound> m_ActiveEventSounds;
    float m_CombatIdleSeconds = 0.0f;
    // Phaseの経過時間（ゲーム時間の秒）。再生速度には影響されない。
    float m_PhaseElapsedSeconds = 0.0f;
    float m_PreviousPhaseSeconds = 0.0f;
    bool m_IsGroundJumpRequested = false;
    float m_JumpGraceRemainingSeconds = 0.0f;
    bool m_IsJustEvadeRequested = false;
    bool m_CanCounterFromJustEvade = false;
    bool m_WasJustEvadeAirborne = false;
    bool m_HasStartedAirCounterSlashes = false;
    std::uint64_t m_JustEvadeAttackerId = 0;
    std::uint64_t m_HeavyCounterTargetId = 0;
    DirectX::SimpleMath::Vector3 m_JustEvadeWarpDirection{};
    bool m_IsWarpSlashActive = false;
    float m_SlowMotionRemainingSeconds = 0.0f;
    // 始めたスローの全体の長さと時間倍率。
    float m_SlowMotionSeconds = 0.0f;
    float m_SlowMotionTimeScale = 1.0f;
    bool m_IsJustParryRequested = false;
    // 次に始まる待機で運鏡を出すか。待機が始まる時に m_IsParryShotEnabled へ移す。
    bool m_IsParryShotRequested = false;
    bool m_IsParryShotEnabled = false;
    std::uint64_t m_ParriedEnemyId = 0;
    // まだ向いていない、弾いた攻撃の進む向きと、次に向くまでの実時間。
    std::vector<DirectX::SimpleMath::Vector3> m_PendingParryDirections;
    float m_ParryTurnRemainingSeconds = 0.0f;
    // 反撃で詰める全体の移動量（ワールド座標、水平）。
    DirectX::SimpleMath::Vector3 m_ParryCounterDisplacement{};
    DirectX::SimpleMath::Vector3 m_DashDirection{};
    // ダッシュ開始時の水平速度。踏み込みの間にこの速度から 0 へ落とす。
    DirectX::SimpleMath::Vector3 m_DashEntryVelocity{};
    // 敵の攻撃がダッシュの出発位置に届くかを調べるため、移動前の受撃形状を残す。
    std::optional<BoundingCapsule> m_DashStartCapsule;
    float m_DashPlantSeconds = 0.0f;
    // ダッシュの実際の終了秒数。ボタンを放すと Phase の長さより短くなる。
    float m_DashEndSeconds = 0.0f;
    // ダッシュ攻撃（地上のダッシュ中に出した AttackA）。距離 0 は通常の A。開始時の水平の速さから踏み込みを始める。
    float m_DashAttackDistance = 0.0f;
    float m_DashAttackStartSpeed = 0.0f;
    // 溜めきった重攻撃の詰め寄り。段階は放した時点で決まる（m_HoldReleaseSeconds）。
    bool m_IsHeavyRushing = false;
    float m_HeavyRushSeconds = 0.0f;
    // 放した段階の詰め寄りの値。設定の適用で ChargeLevels が置き換わっても残るよう、値で写しておく。速さ 0 は詰めていない。
    float m_HeavyRushSpeed = 0.0f;
    float m_HeavyRushMaxDistance = 0.0f;
    float m_HeavyRushStopDistance = 0.0f;
    DirectX::SimpleMath::Vector3 m_HeavyRushDirection = DirectX::SimpleMath::Vector3::Zero;
    // 走り続ける意図（入力が Run でなくても走る）。Actionとは独立し、停止・Walk・攻撃開始で解除する。
    bool m_HasRunIntent = false;
    // 地上の前方ダッシュで反推による減速を始めたか。
    bool m_IsDashReversed = false;
    bool m_IsWalkRequested = false;
    bool m_HasMoveInput = false;
    DirectX::SimpleMath::Vector3 m_PreviousMoveDirection{};
    float m_MoveTurnRadiansThisFrame = 0.0f;
    float m_LastTurnSign = 1.0f;
    DirectX::SimpleMath::Vector3 m_AttackMoveDirection{};
    DirectX::SimpleMath::Vector3 m_PreviousRunDirection{};
    float m_RunDirectionMemorySeconds = 0.0f;
    // 走行・Jog を最後に表示してからの猶予。放す途中で浅い傾き（Walk）を通っても止まる演出にする。
    float m_RunToStopGraceSeconds = 0.0f;
    // 前方ダッシュの終了で止まる演出を要求した。次の通常状態の選択で一度だけ使う。
    bool m_IsRunToStopRequested = false;
    // 走行・Jog から止まる演出へ移るときの受け渡し。前の素材との混合中は Root Motion を使わず、
    // 放したときの速さから素材の出だしの速さへ滑らかに減速して運ぶ（前方ダッシュの収束と同じ考え方）。
    bool m_IsRunToStopCarrying = false;
    float m_RunToStopCarrySpeed = 0.0f;
    DirectX::SimpleMath::Vector3 m_RunToStopCarryDirection = DirectX::SimpleMath::Vector3::Zero;
    // 通常移動の現在の速さ（旋回による減速を掛ける前）。Actionから戻るときはその速さを引き継ぐ。
    float m_LocomotionSpeed = 0.0f;
    // 入力を放した後に滑って止まるための、最後の歩法の方向と Deceleration。
    DirectX::SimpleMath::Vector3 m_LocomotionDirection{};
    float m_LocomotionDeceleration = 0.0f;
    float m_ActionStartYaw = 0.0f;
    float m_AttackTurnStartYaw = 0.0f;
    float m_AttackTurnTargetYaw = 0.0f;
    float m_AttackTurnProgress = 1.0f;
    // 接地するまで空中ジャンプは一回。要求と物理の適用を同じ更新内で処理する。
    bool m_HasUsedDoubleJump = false;
    bool m_HasUsedAirDash = false;
    // 空中攻撃は一段目 → 二段目 → 三段目の順で、接地するまで一回ずつ。
    bool m_HasUsedAirAttack = false;
    bool m_HasUsedAirAttackB = false;
    bool m_HasUsedAirAttackC = false;
    // 地上ダッシュが終わってからの冷却の残り。0 になるまで次の地上ダッシュは先行入力として待つ。
    float m_DashCooldownRemainingSeconds = 0.0f;
    float m_DroneBeamCooldownRemainingSeconds = 0.0f;
    bool m_IsDoubleJumpRequested = false;
    // 空中攻撃の跳ね上がりと、空中の光線の反動。AirHop イベントが要求し、同じ更新の移動で一度だけ与える。
    bool m_IsAirAttackHopRequested = false;
    // 押し続けの規則（holdSeconds）ごとの押下秒数。添字は現在の規則の一覧と同じ。一覧が変わったら数え直す。
    std::vector<float> m_TransitionHoldSeconds;
    const std::vector<LucianTransitionRule>* m_TransitionHoldRules = nullptr;
};
