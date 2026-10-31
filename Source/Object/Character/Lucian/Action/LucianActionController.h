#pragma once

#include <cstdint>
#include <optional>
#include <vector>
#include <SimpleMath.h>
#include "Object/Character/ActionHint.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Animation/LucianAnimationTransitions.h"
#include <span>

class LucianCharacter;
struct StageCollisionData;

// Lucian 専用の動作規則・先行入力・実行状態を所有する。
class LucianActionController final
{
public:
    using ActionState = LucianActionState;
    enum class Result { Rejected, NotImplemented, Started };
    struct Input
    {
        DirectX::SimpleMath::Vector3 Direction{};
        bool IsWalkRequested = false;
        bool IsRunRequested = false;
        bool IsDashPressed = false;
        bool IsJumpPressed = false;
        // 空中で押し続けると子機を掴む。
        bool IsJumpHeld = false;
        bool IsAttackPressed = false;
        bool IsHeavyAttackPressed = false;
        // 押し続けている間 true。溜めなど Hold 段階の継続や、長押しの派生に使う。
        bool IsAttackHeld = false;
        bool IsHeavyAttackHeld = false;
    };

    // 当フレームに通過した動作イベント。閃避も同じ通知経路を使う。
    struct Event
    {
        ActionState Action;
        LucianPhase Phase;
        std::string Name;
    };
    // 当フレームの粒子効果要求。PhaseSerial が 0 なら動作全体に属する。
    struct EffectStart
    {
        std::string Effect;
        DirectX::SimpleMath::Vector3 Offset{};
        std::uint64_t ActionSerial = 0;
        std::uint64_t PhaseSerial = 0;
    };
    // ===== 動作の流れと外部への通知 =====
    void BeginFrame() { m_TriggeredEvents.clear(); m_StartedEffects.clear(); }
    std::span<const Event> GetTriggeredEvents() const { return m_TriggeredEvents; }
    // 衝突通知後の成功イベント。BeginFrame まで保持する。
    void NotifyJustEvade() { m_TriggeredEvents.push_back({m_State, m_Phase, "JustEvade"}); }
    std::span<const EffectStart> GetStartedEffects() const { return m_StartedEffects; }
    // 段階が始まる・終わるたびに変わる番号。循環効果はこの番号が変わったら止める。
    std::uint64_t GetEventActionSerial() const { return m_EventActionSerial; }
    std::uint64_t GetPhaseSerial() const { return m_PhaseSerial; }

    ~LucianActionController();
    explicit LucianActionController(LucianCharacter& character) : m_Character(character) {}
    ActionState GetState() const { return m_State; }
    // 現在の動作が与える攻撃。溜めた動作は、放した時点の溜め段階の攻撃を返す。設定がなければ nullptr。
    const AttackSettings* GetActiveAttack() const;
    // 正式開始ごとに変わる番号。段階の切替では変わらないため、命中の重複除外に使う。
    std::uint64_t GetActionInstanceId() const { return m_ActionInstanceId; }
    // 不定長の動作は nullopt。段階が切り替わっても進度を巻き戻さない。
    std::optional<float> GetActionProgress() const;
    std::optional<float> GetTotalActionSeconds() const;
    // 操作判定を読むだけで、入力・時間・回数を消費しない。outHints は毎回作り直す。
    void GetActionHints(const Input& input, std::vector<ActionHint>& outHints) const;

    // 毎フレームの入力と更新。並行操作は両者の間で実行する。
    void HandleInput(const Input& input, float gameDeltaTime, float realDeltaTime);
    void Update(const Input& input, const StageCollisionData& collision, float deltaTime);

    // 外部からの動作要求と取消。
    Result TryStart(ActionState action, const DirectX::SimpleMath::Vector3& direction);
    void RequestAttack(const DirectX::SimpleMath::Vector3& direction);
    void Cancel();
    // 保存中の先行入力を捨てる。
    void ClearBufferedInput();
    void ResetCombatIdleTime() { m_CombatIdleSeconds = 0.0f; }

    // 強制中断（被弾動作を伴う攻撃と死亡）。
    void OnKnockback();
    void OnDeath();

    // 向きに追従するもの（子機など）が使う向き。回転攻撃の間は回転につられないよう、回転の外側の向きを返す。
    float GetFollowYaw() const;

    // ===== 状態の判定 =====
    // 状態の分類はすべて LucianActionTable::kStates の一行で決める。ここで状態を列挙しない。
    // 攻撃動作か。攻撃判定（HitboxOn）はこの動作の揮刀中だけ開く。
    static bool IsAttack(ActionState state) { return LucianActionTable::GetState(state).IsAttack; }

private:
    // 動作の中の段階。A／B は揮刀と収刀、空中重攻撃は上昇・待機・落下・着地。
    using ActionPhase = LucianPhase;
    // 次の表示と、その再生設定を一組で渡す。Phase は呼び出し中だけ借用する。
    struct AnimationPreview
    {
        std::optional<LucianAnimationState> Animation;
        const LucianActionPhaseSettings* Phase = nullptr;
    };
    // 先行入力は一つだけ。受付条件を満たす後の入力が、前の入力を方向と有効時間ごと置き換える。
    // 範囲が開いたかを開始時に確かめ直すため、保存した規則ごと持つ。
    struct BufferedAction
    {
        LucianTransitionRule Rule;
        DirectX::SimpleMath::Vector3 Direction;
        // ゲーム時間の有効期限。アニメーションの速度とは独立。
        float RemainingSeconds = 0.0f;
    };
    struct MovementInput
    {
        DirectX::SimpleMath::Vector3 Direction;
        bool IsMoving;
        bool IsWalkRequested;
        bool IsRunRequested;
        bool IsMovementLocked;
        bool IsJumpRequested;
    };

    // ===== 動作の流れ =====
    // 接続規則（assets/settings/lucian.json の transitions／freeTransitions）。
    const std::vector<LucianTransitionRule>& GetCurrentTransitions() const;
    bool PreviewHeldTransition(const Input& input, AnimationPreview& preview) const;
    std::optional<float> GetTransitionDelaySeconds(const LucianTransitionRule& rule) const;
    std::optional<float> GetWindowDelaySeconds(const LucianActionWindowSettings& window) const;
    // 規則を試す（開始・先行入力の保存）。どちらかをしたら true。
    bool TryTransition(const LucianTransitionRule& rule, std::size_t ruleIndex, const Input& input);
    void UpdateTransitionHoldSeconds(const Input& input, float deltaTime);

    // 動作の開始。BeginAction は開始条件を確認済みの動作だけを受け取る。
    bool BeginAction(ActionState action, const DirectX::SimpleMath::Vector3& direction);
    bool BeginActionAnimation(ActionState action, bool canRestartAnimation = true);
    void InitializeActionState(ActionState action);
    void ResetActionTiming();
    AnimationTransitionSettings MakeTransition(LucianAnimationState to, const LucianActionPhaseSettings* phase) const;
    bool EnterPhase(std::size_t index);
    void UpdateHoldRelease(const Input& input);
    const LucianActionSettings* GetCurrentActionSettings() const;
    const LucianActionPhaseSettings* GetCurrentPhaseSettings() const;
    LucianAnimationState GetActionAnimation(ActionState action) const;
    float GetPhaseDurationSeconds(const LucianActionPhaseSettings& phase) const;
    std::optional<float> GetEventPhaseSeconds(const LucianActionEventDefinition& event) const;
    void BeginActionEvents(bool isFirstPhase);
    void DispatchActionEvents(float previousPhaseSeconds);
    void EmitActionEvent(const LucianActionEventDefinition& event);
    void EndActionEvents();
    void StopEventSounds(bool isWholeAction);

    // 先行入力。
    bool TryConsumeBufferedAction();

    MovementInput MakeMovementInput(const Input& input) const;

    // 動作の終了と次の表示。ExitCurrentAction の実装は LucianAction_AnimationEvents.cpp に置く。
    void UpdateCompletion(const Input& input);
    void FinishAction();
    void ExitCurrentAction();
    void UpdateEarlyTransition(const Input& input);

    // 状態と時間の問い合わせ。
    const LucianActionSettings* GetCurrentAttackSettings() const;

    LucianAnimationState GetCurrentAnimation() const;
    float GetActionElapsedSeconds() const;
    float GetActionDurationSeconds() const;

    // 通常移動・跳躍・着地（LucianAction_Locomotion.cpp）。
    bool BeginLocomotionAction(ActionState action);
    bool BeginCombatIdle();
    bool BeginJumpStart();
    bool BeginDoubleJump();
    LucianAnimationState GetGroundAnimation(const Input& input) const;
    void PreviewLocomotion(const Input& input, std::optional<LucianAnimationState>& next) const;
    void ApplyMovement(
        float deltaTime,
        const StageCollisionData& collision,
        const MovementInput& input,
        float attackMoveSpeed);
    bool UpdateLocomotionState(float deltaTime, const MovementInput& input);

    // 走行転向（LucianAction_RunTurn.cpp）。
    bool BeginRunTurn();
    DirectX::SimpleMath::Vector3 UpdateRunTurnVelocity(
        const DirectX::SimpleMath::Vector3& translation,
        float yaw,
        float deltaTime);
    void UpdateRunTurnCompletion();
    void RebaseRunTurnBlend(const DirectX::SimpleMath::Matrix& worldBeforeMovement);

    // 閃避（LucianAction_Dash.cpp）。
    bool BeginDashForward(const DirectX::SimpleMath::Vector3& direction);
    bool BeginDashBackward(const DirectX::SimpleMath::Vector3& direction);
    void EnterDash(const DirectX::SimpleMath::Vector3& direction);
    DirectX::SimpleMath::Vector3 UpdateDashVelocity(float deltaTime);
    void UpdateDashCompletion(const Input& input);

    // 各動作の開始・更新・接地・先行表示は、同名の LucianAction_*.cpp にまとめる。
    bool BeginAttackA();
    void UpdateAttackA(const Input& input);
    void PreviewAttackA(AnimationPreview& preview);

    bool BeginAttackB(const DirectX::SimpleMath::Vector3& direction);
    void UpdateAttackB(const Input& input);
    void PreviewAttackB(AnimationPreview& preview);

    bool BeginAttackC(const DirectX::SimpleMath::Vector3& direction);
    void UpdateAttackC();

    bool BeginHeavyAttack(const DirectX::SimpleMath::Vector3& direction);
    void UpdateHeavyAttack();

    bool BeginAirHeavyAttack(const DirectX::SimpleMath::Vector3& direction);
    void UpdateAirHeavyAttack();
    void ApplyAirHeavyAttackMovement(const StageCollisionData& collision, float deltaTime);
    void PreviewAirHeavyAttack(std::optional<LucianAnimationState>& next) const;

    bool BeginAirAttack();
    void UpdateAirAttack(const Input& input);
    bool LandAirAttack(const DirectX::SimpleMath::Vector3& moveDirection);
    void ApplyAirAttackMovement(const StageCollisionData& collision, float deltaTime);

    bool BeginSpinAttack(const DirectX::SimpleMath::Vector3& direction);
    DirectX::SimpleMath::Vector3 UpdateSpinAttackVelocity();
    void UpdateSpinAttack();

    bool BeginPodHold();
    void UpdatePodHold(const Input& input);
    bool LandPodHold();
    void ApplyPodHoldMovement(const StageCollisionData& collision, const MovementInput& input, float deltaTime);

    // 攻撃共用の計算と刀の準備（LucianAction_AttackCommon.cpp）。
    void EnterSwordAttack(const DirectX::SimpleMath::Vector3& direction);
    DirectX::SimpleMath::Vector3 UpdateAttackVelocity(float speed, float deltaTime);
    static float AttackDistanceAt(float normalizedTime, const LucianActionPhaseSettings& settings);
    void ApplySpinRotation();
    void FaceSpinExit(const DirectX::SimpleMath::Vector3& moveDirection);

    // ===== 状態・条件の判定 =====
    static bool IsDirectionPresent(const DirectX::SimpleMath::Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }
    static bool IsDash(ActionState state) { return state == ActionState::DashForward || state == ActionState::DashBackward; }
    static bool IsHeavyAttack(ActionState state) { return state == ActionState::HeavyAttack || state == ActionState::AirHeavyAttack; }
    // 空中で始まり、接地で段階が進む動作。地上動作の「空中へ出たら終える」規則を受けない。
    static bool IsAirAction(ActionState state) { return LucianActionTable::GetState(state).IsAirAction; }
    // 終了を自身で決める動作。通常移動の状態選択に上書きされない。
    static bool IsExclusive(ActionState state) { return LucianActionTable::GetState(state).IsExclusive; }
    bool IsInRecovery() const { return m_Phase == ActionPhase::Recovery; }
    // 攻撃判定・前進・旋回の対象。連段受付は収刀中も全体進度で判定する。
    bool IsInAttackSwing() const { return IsAttack(m_State) && !IsInRecovery(); }

    // 移り先の動作が自身で持つ開始条件。時間の範囲・入力・接地などは規則が確かめる。
    bool CanStartAction(ActionState targetState, const DirectX::SimpleMath::Vector3& direction) const;
    bool CanHandleActionInput(const DirectX::SimpleMath::Vector3& direction) const;
    bool IsTransitionHoldSatisfied(const LucianTransitionRule& rule, std::size_t ruleIndex) const;
    static bool IsTransitionInputActive(const LucianTransitionRule& rule, const Input& input);
    bool AreTransitionConditionsMet(const LucianTransitionRule& rule, const DirectX::SimpleMath::Vector3& direction) const;
    bool IsPhaseFinished() const;
    bool IsHoldInputHeld(const Input& input) const;
    bool IsMovementLocked() const;
    bool CanStartRunTurn(const DirectX::SimpleMath::Vector3& direction) const;
    bool CanContinueDashAsRun(const Input& input) const;

    // キャラクターと同じ寿命のメンバー。資源・物理・装備の所有権は移さない。
    LucianCharacter& m_Character;
    ActionState m_State = ActionState::Locomotion;
    ActionPhase m_Phase = ActionPhase::Main;
    std::uint64_t m_ActionInstanceId = 0;
    // Hold 段階でボタンを放した時点の段階内の秒数。放すまでは nullopt。終了判定と溜め段階の決定に使う。
    std::optional<float> m_HoldReleaseSeconds;
    // Hold 段階を放した時点で決まる溜め段階。nullopt は動作の基本の攻撃。
    std::optional<std::size_t> m_ChargeLevel;
    std::optional<BufferedAction> m_BufferedAction;
    std::vector<Event> m_TriggeredEvents;
    std::vector<EffectStart> m_StartedEffects;
    std::uint64_t m_PhaseSerial = 0;
    std::uint64_t m_EventActionSerial = 0;
    bool m_IsEventActionActive = false;
    // 実行開始時の予定を保持する。編集中の値で発行済みイベントを再評価しない。
    std::vector<LucianActionEventDefinition> m_EventDefinitions;
    std::vector<bool> m_EventFired;
    std::vector<std::pair<LucianPhase, float>> m_EventPhaseDurations;
    struct EventSound { std::string Name; bool IsPhaseOwned = false; };
    std::vector<EventSound> m_EventSounds;
    float m_CombatIdleSeconds = 0.0f;
    // 段階の経過時間（ゲーム時間の秒）。再生速度には影響されない。
    float m_PhaseElapsedSeconds = 0.0f;
    float m_PreviousPhaseSeconds = 0.0f;
    bool m_IsGroundJumpRequested = false;
    DirectX::SimpleMath::Vector3 m_DashDirection{};
    // Run 意図は動作とは独立。停止・Walk・攻撃開始で解除する。
    bool m_IsRunning = false;
    bool m_CanDashStartRun = false;
    bool m_IsWalkRequested = false;
    bool m_HasMoveInput = false;
    DirectX::SimpleMath::Vector3 m_PreviousMoveDirection{};
    float m_LastTurnSign = 1.0f;
    DirectX::SimpleMath::Vector3 m_AttackMoveDirection{};
    DirectX::SimpleMath::Vector3 m_PreviousRunDirection{};
    float m_RunDirectionMemorySeconds = 0.0f;
    // 通常移動の現在の速さ（旋回による減速を掛ける前）。動作から戻るときはその速さを引き継ぐ。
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
    bool m_IsDoubleJumpRequested = false;
    // 空中攻撃の跳ね上がりは、開始後最初の移動更新で一度だけ与える。
    bool m_IsAirAttackHopRequested = false;
    // 押し続けの規則（holdSeconds）ごとの押下秒数。添字は現在の規則の一覧と同じ。一覧が変わったら数え直す。
    std::vector<float> m_TransitionHoldSeconds;
    const std::vector<LucianTransitionRule>* m_TransitionHoldList = nullptr;
};
