/// @file
/// @brief Lucian のアクション設定とイベント名の定義。
#pragma once

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <SimpleMath.h>
#include "Camera/GameplayCameraSettings.h"
#include "Collision/AttackSettings.h"
#include "Graphics/Animation/AnimationPlaybackEvent.h"
#include "Object/Character/Lucian/Animation/LucianAnimationDefinition.h"

/// プレイヤーの正式な動作状態。表示するアニメーションの種類とは別に管理する。
enum class LucianActionState
{
    Locomotion, CombatIdle, RunTurn180, DashForward, DashBackward,
    AttackA, AttackB, AttackC,
    HeavyAttack, AirHeavyAttack, AirAttack, AirAttackB, AirAttackC, SpinAttack, JumpStart, Airborne, Landing, DoubleJump,
    DroneHold, SelfDestruct, Dead,
    JustEvade, JustEvadeAttack, Run, AirDashForward, AirDashBackward, AirJustEvadeAttack, JustEvadeWarp, DroneBeam, AirDroneBeam, LaunchAttack, LaunchRiseAttack, SlamAttack,
    Guard, JustParry, ParryCounter,
    Count,
};

/// Phaseの終了条件。TimeAndStop は時間を過ぎ、素材が停止位置（StopClipRatio）に達したら終える（JSON は "TimeAndHold"）。
/// Input／Grounded／TimeAndStop／Hold は全体の長さが未確定なので、Action全体の進度を持たない。
/// Hold はActionを始めた入力を放し、素材が停止位置に達したら終える。
/// SlowMotion はジャスト回避・ジャストパリィのスロー残り時間を使い、独立した秒数を持たない。
enum class LucianPhaseEnd { Animation, Time, Grounded, Input, TimeAndStop, Hold, SlowMotion };
enum class LucianPhase { Main, Recovery, Rise, Hover, Fall, Landing, Charge };

/// 動作の一段階に対応する再生範囲、時間、終了条件と移動の設定。
struct LucianActionPhaseSettings
{
    bool IsValid() const;
    bool IsSpinLeanDegreesValid() const;
    float GetDurationSeconds(float fullClipSeconds) const;
    /// 先行表示に使う段階の長さ。TimeAndStop は指定時間と停止位置に到達する時間の長い方を返す。入力待ち・接地・溜めは nullopt。
    std::optional<float> GetFixedEndSeconds(float fullClipSeconds) const;
    LucianPhase Phase = LucianPhase::Main;
    LucianAnimationState Animation = LucianAnimationState::Count;
    LucianPhaseEnd End = LucianPhaseEnd::Input;
    // ゲーム時間の秒数。Time などはPhaseの長さ、Animation では 0 が素材の再生範囲全体で、正の値はその上限。
    float DurationSeconds = 0.0f;
    bool IsLedgeFallAllowed = false;
    float ForwardDistance = 0.0f;
    float MoveStartClipRatio = 0.0f;
    float MoveEndClipRatio = 1.0f;
    float RiseHeight = 0.0f;
    // 下降速度。空中攻撃と空中の光線では落ちる速さの上限で、0 は抑えない。
    float FallSpeed = 0.0f;
    // Phaseの間に水平に回る回数。整数なら開始時の向きへ戻る。0 は回らない。
    // SlowMotion の待機は負の値で逆方向へ回せる。
    float SpinTurns = 0.0f;
    float SpinLeanDegrees = 0.0f;
    LucianPlaybackSettings Playback;
    // 開始時点で長さが決まる終了条件か（Action全体の進度や比率の窓を使える）。
    bool IsTimed() const
    {
        return End == LucianPhaseEnd::Animation || End == LucianPhaseEnd::Time || End == LucianPhaseEnd::SlowMotion;
    }
};

/// 動作イベントの時刻の単位。動作全体の比率、段階の比率または秒数、素材の再生位置から選ぶ。
enum class LucianEventTime { ActionRatio, PhaseRatio, PhaseSeconds, ClipRatio };
using LucianEventRepeat = AnimationEventRepeat;

// 動作イベントの名前の書式（設定ファイルの契約）。共通の名前は CharacterEvent で判定する。
// 前置き付きの名前は Sound:音名／Footstep:音名／Effect:効果名／Camera:運鏡名／Expression:表情名。
/// 接地時に鳴らす足音の名前に付ける前置き。
inline constexpr std::string_view kLucianFootstepEventPrefix = "Footstep:";
inline constexpr std::string_view kLucianExpressionEventPrefix = "Expression:";
enum class LucianActionEventKind { Invalid, HitboxOn, HitboxOff, Sound, Effect, Camera, Expression, Shockwave, Shake, Afterimage, AirHop, Footstep };
/// イベント名から種類を判定する。未対応の名前や、素材名のない前置きだけの入力は Invalid を返す。
LucianActionEventKind GetLucianActionEventKind(std::string_view name);
/// 固定名の種類の名前。前置き付きの種類と Invalid は空。
std::string_view GetLucianActionEventFixedName(LucianActionEventKind kind);
/// 前置き付きの種類の資源名。それ以外の種類は空。
std::string_view GetLucianActionEventResourceName(std::string_view name);

enum class LucianEffectAttach { Character, Sword };

/// 設定した再生位置を通過したときに実行する動作イベント。
struct LucianActionEventDefinition
{
    bool IsValid(const std::vector<LucianActionPhaseSettings>& phases) const;
    LucianEventTime TimeBasis = LucianEventTime::ActionRatio;
    float Time = 0.0f;
    std::string Name;
    std::optional<LucianPhase> Phase;
    LucianEventRepeat Repeat = LucianEventRepeat::Once;
    /// Footstep: で接地した位置に一度だけ出す粒子の名前。空なら発射しない。
    std::string FootstepDust;
    // Effect: の発射位置。Character は Lucian の局所座標（前方は -Z）、Sword は剣身の根元からの剣の局所座標。
    DirectX::SimpleMath::Vector3 Offset{};
    // Effect: の貼り付け先。Sword は発射位置と向き（局所 Y が刀身方向）が剣の動きに追従する。
    LucianEffectAttach Attach = LucianEffectAttach::Character;
    // Effect: を所有する Phase が終わった後も、発射を続ける秒数（Action が変わったときは続けない）。
    float LingerSeconds = 0.0f;
    SoundPlayback Playback = SoundPlayback::Default;
};

/// 接続規則が有効な範囲。Phase がなければ動作全体、指定時はその段階の進度（0～1）を使う。
/// 終了時刻が未定の段階には、その段階全体を指定する。
struct LucianActionWindowSettings
{
    bool IsValid(const std::vector<LucianActionPhaseSettings>& phases) const;
    bool IsWholeAction() const { return !Phase && StartRatio == 0.0f && EndRatio == 1.0f && !IsEndExclusive; }
    std::optional<LucianPhase> Phase;
    float StartRatio = 0.0f;
    float EndRatio = 1.0f;
    bool IsEndExclusive = false;
};

// 接続規則の入力。Pressed は押した瞬間、Held は押し続けている間、Move は移動入力がある間（歩き指定を除く）。
enum class LucianTransitionInput { LightAttackPressed, LightAttackHeld, HeavyAttackPressed, HeavyAttackHeld, JumpPressed, JumpHeld, DashPressed, PodProgramPressed, GuardHeld, JustEvadeSucceeded, JustParrySucceeded, Move };

/// 「この時間の範囲で、この入力があり、条件を満たせば Target へ移る」という一行。
/// 規則の一覧は上から順に試し、最初に始まった（または先行入力として保存した）規則で終える。上の行ほど優先。
/// 移った先のActionが自身で持つ条件（二段ジャンプの残り回数など）は、そのActionの CanStart が確かめる。
struct LucianTransitionRule
{
    // phases は規則を持つActionのPhase。通常状態の規則（FreeTransitions）は nullptr で、時間の範囲を持たない。
    bool IsValid(const std::vector<LucianActionPhaseSettings>* phases) const;
    LucianTransitionInput Input = LucianTransitionInput::LightAttackPressed;
    LucianActionState Target = LucianActionState::Count;
    LucianActionWindowSettings Window;
    // 条件。未指定は問わない。
    std::optional<bool> IsGrounded;
    std::optional<bool> HasDirection;
    // 範囲が開く前に押した入力を覚えておく秒数。0 は覚えない。Pressed の入力だけが使う。
    float BufferSeconds = 0.0f;
    // 規則が有効な間に、押し続けていなければならない秒数。Held の入力だけが使う。
    float HoldSeconds = 0.0f;
};

/// 溜めを放した時、MinSeconds に達した最後の溜め段階の攻撃を使う。どれにも届かなければ Action の Attack を使う。
struct LucianChargeLevelSettings
{
    float MinSeconds = 0.0f;
    AttackSettings Attack;
    // 放したら溜めの構えのまま、ロック中か画面で狙える敵へ高速で詰めてから振る（居合）。RushSpeed 0 は詰めない。
    // 詰めている間は無敵。相手との距離が RushStopDistance 以下になるか、RushMaxDistance 分の時間で振りへ移る。
    float RushSpeed = 0.0f;
    float RushMaxDistance = 0.0f;
    float RushStopDistance = 0.0f;
    // 詰めている間だけ出す循環エフェクト（particles.json の effects）。空なら出さない。
    std::string RushEffect;
};

// 一Actionの完全な設定。調整値は assets/settings/lucian.json の actionDefaults と各Actionの差分に置く。
// 速度・距離はワールド単位、時間は秒、ClipRatio は素材全体に対する再生位置 0～1。
struct LucianActionSettings
{
    // 攻撃判定は剣身に沿ったカプセル。これはその太さ（ワールド単位）。前進窓とは独立。
    float AttackHitboxRadius = 0.0f;
    AttackSettings Attack; // ダメージ・方向規則・被弾反応。判定の有効期間とは独立。
    // 剣を振るときに引く軌跡（sword_trails.json の styles の名前）。空なら Attack の強度の軌跡を使う。
    std::string SwordTrail;

    float StartSpeed = 0.0f;
    // AirDroneBeam では、AirHop イベントの反動で後ろへ押される初速。Deceleration で 0 まで落とす。
    float MaxSpeed = 0.0f;
    float Acceleration = 0.0f;
    float Deceleration = 0.0f;
    float TurnDegreesPerSecond = 0.0f;
    // 曲線旋回時の最低速度比。
    float MinimumTurnSpeedScale = 0.0f;
    float AccelerationSeconds = 0.0f;
    float DecelerationSeconds = 0.0f;
    // ダッシュ：地面を踏み込む秒数。開始時の速度をこの間に 0 へ落としてから蹴り出す。静止からでも同じ長さ。0 は踏み込まない。
    float PlantSeconds = 0.0f;
    // ダッシュ：最短の長さで、この間だけ無敵。ダッシュボタンと方向を入れ続けると Phase の長さまで伸びる（伸びた分は無敵ではない）。
    float MinDurationSeconds = 0.0f;
    // ダッシュ：このダッシュの途中で攻撃したときのダッシュ攻撃（AttackA の動作）の前進距離。0 は使わない。
    float DashAttackDistance = 0.0f;
    // 地上ダッシュ：終わってから次の地上ダッシュを始められるまでの秒数。冷却中の入力は先行入力として残る。
    // DroneBeam：光線を放ってから次に始められるまでの秒数。放つ前に中断したら冷却しない。
    float CooldownSeconds = 0.0f;

    float TimeoutSeconds = 0.0f;
    float DirectionMemorySeconds = 0.0f;
    // RunToStop 専用の特例：Root Motion を姿勢より何秒遅らせるか。姿勢が先に止まり、体が少し滑ってから止まる。
    // 素材の移動が姿勢より先に止まっているのを補う。詳しくは docs/トラブルシューティング/root-motion-run-to-stop.md。
    float RootMotionDelaySeconds = 0.0f;
    float DirectionDot = 0.0f;
    float TurnSeconds = 0.0f;
    // JumpStart は接地ジャンプ、DoubleJump は空中ジャンプ、AirAttack／AirAttackB／AirAttackC／AirDroneBeam は AirHop イベントで小さく跳ね上がる初速。他のActionでは使わない。
    float JumpVelocity = 0.0f;
    // 足場を離れてから地上ジャンプを受け付ける時間。
    float JumpGraceSeconds = 0.0f;
    // 音・粒子・攻撃判定の予定。各イベントが時間基準を明示する。
    std::vector<LucianActionEventDefinition> Events;
    std::vector<LucianActionPhaseSettings> Phases;
    // このActionの最中に、どの入力でどのActionへ移れるか。自身で終わりを決めるAction（排他Action）だけが持つ。
    // 連段・取消・長押しの派生はすべてここに書き、受付・先行入力・操作提示が同じ規則を読む。
    std::vector<LucianTransitionRule> Transitions;
    // Hold Phaseを持つActionだけが使う。MinSeconds の昇順。
    std::vector<LucianChargeLevelSettings> ChargeLevels;
    const LucianActionPhaseSettings* FindPhase(LucianPhase targetPhase) const
    {
        for (const LucianActionPhaseSettings& phase : Phases)
        {
            if (phase.Phase == targetPhase) return &phase;
        }

        return nullptr;
    }
};

struct LucianJustEvadeAttackSettings
{
    // 敵を浮かせる衝撃力。斬撃の Attack とは別に持つ。
    HitStrength Strength = HitStrength::None;
    float Radius = 0.0f;
    float VerticalRange = 0.0f;
    float RiseHeight = 0.0f;
    // RiseHeight まで上がる時間。主役は動作終了まで同じ高さで浮く。
    float RiseSeconds = 0.0f;
    // 動作の頭から数えて、姿を消して斬る演出の長さ。
    float InvisibleSeconds = 0.0f;
    // 反撃の開始から、敵が落下を始めるまでの秒数。
    float EnemyFallSeconds = 0.0f;
};

struct LucianAirCounterPullSettings
{
    // 敵を引き寄せる衝撃力。斬撃の Attack とは別に持つ。
    HitStrength Strength = HitStrength::None;
    float Radius = 0.0f;
    float Distance = 0.0f;
    float StopDistance = 0.0f;
    float Seconds = 0.0f;
};

/// ジャスト回避後の軽攻撃で、敵の手前へ移る範囲。移動の長さは Phase の durationSeconds。
struct LucianJustEvadeWarpSettings
{
    float MaxDistance = 0.0f;
    // 敵の体の表面から止まる位置までの距離。
    float StopDistance = 0.0f;
};

/// ガードで受けた時の結果。
struct LucianGuardSettings
{
    // 押してからこの秒数（ゲーム時間）の間に受けると、ジャストパリィになる。
    float JustParrySeconds = 0.0f;
    // 受付が終わってから受けた時に通るダメージの割合。
    float DamageRatio = 0.0f;
    // 受けた位置に出すエフェクト。ParryEffect はジャストパリィの時。
    std::string HitEffect;
    std::string ParryEffect;
};

/// ジャストパリィに成功した時のスロー。長さは実時間。
struct LucianParrySlowMotionSettings
{
    float TimeScale = 1.0f;
    float Seconds = 0.0f;
    // 続けて弾いた時に、そこから保つ長さ。残りの方が長ければ縮めない。
    float ChainSeconds = 0.0f;
    // 同時に弾いた攻撃へ一つずつ向き直る間隔。
    float TurnIntervalSeconds = 0.0f;
};

/// ジャストパリィからの反撃で敵へ詰める動き。詰める時間は Charge の durationSeconds。
struct LucianParryCounterDashSettings
{
    // 敵の体の表面から止まる位置までの距離。
    float StopDistance = 0.0f;
};

/// 切り上げで浮かせる高さと時間。主役（LaunchRiseAttack だけ）と敵は同じ高さへ同じ時間で上がる。
struct LucianLaunchSettings
{
    float RiseHeight = 0.0f;
    // 上がり切るまでの秒数。主役はその後、LaunchRiseAttack が終わるまで同じ高さに留まる。
    float RiseSeconds = 0.0f;
    // 敵が上がり切ってから落ち始めるまでの秒数。
    float EnemyHoldSeconds = 0.0f;
};

/// 子機の光線の見た目と届く範囲。判定の太さは Action の AttackHitboxRadius、威力は Attack が持つ。
struct LucianDroneBeamSettings
{
    // 壁がないときの長さと、放ち続ける秒数。
    float Length = 0.0f;
    float Seconds = 0.0f;
    // 弓を構えた左手から子機の中心までの位置（Lucian の向きの座標、前方は -Z）。
    DirectX::SimpleMath::Vector3 HandOffset{};
    // 芯と外側の光の半径。放った瞬間が最も太い。
    float CoreRadius = 0.0f;
    float GlowRadius = 0.0f;
    // 光線が消えた後、周りに巻いた光の筋がほどけて消えるまでの秒数。
    float AfterglowSeconds = 0.0f;
    // 構えた直後、子機の上に開く三本の線の長さと、消えるまでの秒数。
    float MarkLength = 0.0f;
    float MarkSeconds = 0.0f;
    // 光の筋が集まり始める距離と、引き絞ったときの光の玉の半径。
    float GatherDistance = 0.0f;
    float OrbRadius = 0.0f;
    // リニア RGB。1 を超えると光があふれる。
    DirectX::SimpleMath::Vector3 CoreColor{};
    DirectX::SimpleMath::Vector3 GlowColor{};
    // 敵に当たった位置と、光線が止まった壁へ出す particles.json の effects。
    std::string HitEffect;
};

/// 表情一つ分のモーフの重みと、切り替えにかける時間。Expression:名前 のイベントで始まり、Actionが終わると無表情へ戻る。
struct LucianExpressionSettings
{
    // 1 で素材の形になる。弱く見える表情は 1 を超えて強められる。
    static constexpr float kMaxWeight = 2.0f;
    // 鍵はモデルのモーフの名前。書いていないモーフは 0。
    std::map<std::string, float, std::less<>> Weights;
    // 表情の切り替えにかかるゲーム時間（秒）。
    float BlendInSeconds = 0.0f;
    float BlendOutSeconds = 0.0f;
};

/// 各Actionの完全な設定を保持する集合。値は LucianDataLoader がデータファイルから作る。
struct LucianActionSettingsSet
{
    // 全Actionの範囲と相互条件を確認する。
    bool IsValid() const;
    bool IsCompatible(const LucianAnimationDefinitionSet& animationDefinitions) const;

    LucianActionSettings Idle;
    LucianActionSettings CombatIdle;
    LucianActionSettings Walk;
    LucianActionSettings Jog;
    LucianActionSettings Run;
    LucianActionSettings RunTurn180;
    LucianActionSettings DashForward;
    LucianActionSettings DashBackward;
    LucianActionSettings AirDashForward;
    LucianActionSettings AirDashBackward;
    LucianActionSettings AttackA;
    LucianActionSettings AttackB;
    LucianActionSettings AttackC;
    LucianActionSettings JumpStart;
    LucianActionSettings AirIdle;
    LucianActionSettings Land;
    // 走行中にスティックを放したときの止まる演出。通常状態のまま再生し、移動・Actionの入力で即座に取り消せる。
    LucianActionSettings RunToStop;
    // 二段ジャンプも独立したPhase設定を持ち、JumpStart の素材を再利用する。
    LucianActionSettings DoubleJump;
    LucianActionSettings AirHeavyAttack;
    LucianActionSettings HeavyAttack;
    // 空中の軽攻撃。右上から左下、左下から右上、左上から右下の三段。蹴る瞬間に小さく跳ね上がり、ほぼ同じ高さに留まる。
    // ジャンプ回数には数えない。
    LucianActionSettings AirAttack;
    LucianActionSettings AirAttackB;
    LucianActionSettings AirAttackC;
    // 地上の連段で軽攻撃を押し続けたときの派生。回転斬りの姿勢で回りながら、開始時の方向へ直進する。
    LucianActionSettings SpinAttack;
    // 空中で跳躍を押し続けたときに子機を左手で掴み、ゆっくり降りる。
    LucianActionSettings DroneHold;
    LucianActionSettings Dead;
    LucianActionSettings JustEvade;
    LucianActionSettings JustEvadeAttack;
    LucianJustEvadeAttackSettings JustEvadeAttackLift;
    LucianActionSettings AirJustEvadeAttack;
    LucianAirCounterPullSettings AirCounterPull;
    LucianActionSettings JustEvadeWarp;
    LucianJustEvadeWarpSettings JustEvadeWarpMove;
    // 子機を弓に見立てて引き絞り、手を放した瞬間に光線を放つ特殊射撃。
    LucianActionSettings DroneBeam;
    LucianDroneBeamSettings DroneBeamShot;
    // 空中で放つ版。光線の見た目・攻撃・旋回・冷却は DroneBeam の値を使い、自身は素材・時間・空中での動きだけを持つ。
    LucianActionSettings AirDroneBeam;
    // 連段の途中の重攻撃で出す切り上げ。敵だけを浮かせ、自身は地上に残る。
    LucianActionSettings LaunchAttack;
    LucianLaunchSettings Launch;
    // 切り上げの構えの終わりまで重攻撃を押し続けたときの続き。敵と一緒に浮き上がる。攻撃は LaunchAttack の値を使う。
    LucianActionSettings LaunchRiseAttack;
    // 連段 B の途中の重攻撃で出す叩きつけ。小さく跳ぶ動きは素材だけが持ち、Action は地上のまま進む。
    LucianActionSettings SlamAttack;
    // ガード。押してから受付秒数の間に受けるとジャストパリィ、その後は通常のガード。
    LucianActionSettings Guard;
    LucianGuardSettings GuardHit;
    // ジャストパリィに成功した後、スローの間だけ構えを保って反撃を待つ。
    LucianActionSettings JustParry;
    LucianParrySlowMotionSettings JustParrySlowMotion;
    // ジャストパリィからの反撃。弾いた敵の手前へ詰め（Charge）、斬る（Main）。
    LucianActionSettings ParryCounter;
    LucianParryCounterDashSettings ParryCounterDash;

    // 通常状態（待機・移動・空中・着地など、排他Actionでない状態）から始められるActionの規則。
    std::vector<LucianTransitionRule> FreeTransitions;

    // Expression:名前 が参照する表情。鍵は名前。
    std::map<std::string, LucianExpressionSettings, std::less<>> Expressions;

    // 全Actionを順に調べる用途（資源の事前読み込み・検証など）に使う。順序と対象は LucianActionTable::kActionSettings。
    std::vector<std::reference_wrapper<const LucianActionSettings>> GetAllActionSettings() const;

    // 状態が使うAction設定。汎用設定を持たない状態は nullptr。呼び出し側で確認する。対応は LucianActionTable::kActionStates。
    const LucianActionSettings* Find(LucianActionState actionState) const;

    // Animationの初期 Playback を持つPhase（IsAnimationPlaybackSource のActionから探す）。同じ素材を使う後続PhaseはAction側が開始時に適用する。
    // FindPhasePlayback はそのPhaseの Playback を返す。適用中の表は LucianAnimationController::FindAppliedPlayback で読む。
    const LucianActionPhaseSettings* FindAnimationPhase(LucianAnimationState animationState) const;
    const LucianPlaybackSettings* FindPhasePlayback(LucianAnimationState animationState) const
    {
        const LucianActionPhaseSettings* phase = FindAnimationPhase(animationState);
        if (phase)
        {
            return &phase->Playback;
        }
        return nullptr;
    }
#if defined(_DEBUG)
    /// particles.json のエフェクト名を書いている場所をすべて渡す。書き換えてもよい。
    void VisitEffectNames(const std::function<void(std::string& effectName)>& visit);
#endif
};
