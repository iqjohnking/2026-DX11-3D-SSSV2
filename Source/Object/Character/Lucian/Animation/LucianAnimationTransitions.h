#pragma once

/*
アニメーション遷移の時間設定：From（現在のアニメーション A）→ To（目標のアニメーション B）

■ 時間の単位と秒数への換算
    0～1 の値は、各アニメーションの全クリップに対する再生位置を表す。0.3 は 30%。
    GetFullClipSeconds(state) は、クリップの長さを PlaybackSpeed で割った実再生秒数。
    開始位置の秒数 = 対象クリップの実再生秒数 × 正規化位置。
    PlaybackSpeed を変えると換算秒数は変わるが、指定した再生位置の割合は変わらない。

■ EarlySeconds：A の Phase が終わる何秒前に先行表示を始めるか（JSON: earlySeconds、UI: Early Seconds）
    BeforeEnd のときだけ使う。秒（ゲーム時間）。終わりを基準にするので、
    A の停止位置（holdClipRatio）・再生速度・DurationSeconds を変えても、終わりの手前の同じ秒数で始まる。
    素材の割合で始点を書くと、停止位置を変えたときに始点が取り残される（停止位置より後ろの始点は永遠に来ない）。

■ TargetStartClipRatio：B のどこから再生するか（JSON: targetStartClipRatio、UI: Target Start Clip Ratio）
    B の全クリップに対する 0～1 の開始位置。A の現在時刻は変更しない。
    UI の Target Start Seconds = GetFullClipSeconds(B) × TargetStartClipRatio。
    割合と秒数は同じ設定の別表示であり、両方を加算しない。
    0.3 なら B の先頭 30% を飛ばす。入力待ちの待機・移動の表示にだけ使う。
    B が動作の段階（終了条件が Input 以外）の場合は無視し、
    動作側の phases[].playback.startClipRatio から再生する。前段を飛ばす場合は動作側で指定する。

■ BlendSeconds：A の姿勢から B の姿勢へ混ぜる更新時間（秒。ゲーム中は時間倍率に従う）
    0.15 は 0.15 秒。クリップの割合ではなく、PlaybackSpeed でも割らない。
    ブレンド終了と、攻撃・収刀の正式な動作終了は別の判定。

■ StartMode：先行表示をするか
    正式な遷移は常に動作側が要求した時点で始まる。遷移設定で開始を遅らせることはない。
    Immediate：先行表示をしない。EarlySeconds は使わない。
    BeforeEnd（JSON も "BeforeEnd"）：次の候補が分かり、A の Phase の残りが EarlySeconds 以下になったら、表示専用の B を先に混ぜる。
        EarlySeconds = BlendSeconds なら、混合がちょうど Phase の終わりで済む。
        Phase の残り秒数は動作側が渡す（放して短くなったダッシュも実際の終わりで数える）。
        終わりが決まらない Phase（入力待ち・溜めなど）では先行表示しない。
        正式動作の時計・攻撃イベント・収刀終了・入力解放は元の規則で進む。
        表示が収刀や次の攻撃になっても、正式な攻撃判定が残る場合がある。
        正式に B へ移る時、先行表示済みの姿勢は巻き戻さない。表示時刻と正式時刻は異なり得る。

■ 例（説明用に A の Phase = 0.8 秒、B = 1.0 秒と仮定）
    EarlySeconds = 0.2：A の 0.6 秒地点で先行表示を始める。
    TargetStartClipRatio = 0.3：B の 0.3 秒地点から再生。
    BlendSeconds = 0.15：混合に 0.15 秒使う。
    実際の秒数は F3 の遷移エディターの時間軸で確認する。

攻撃イベント、収刀時間と移動キャンセルは LucianActionSettings.h（assets/settings/lucian.json）を参照する。
この設定だけで動作の許可条件と時間は変更しない。
*/

#include <map>
#include <optional>
#include <string>
#include "Graphics/Animation/Animator.h"
#include "Object/Character/Lucian/Animation/LucianAnimationDefinition.h"

enum class AnimationTransitionStartMode { Immediate, BeforeEnd };

/// Actionの許可とは分離した、Animation A → B の表示設定。値は設定ファイルが持ち、ここは中性値だけを置く。
struct AnimationTransitionSettings
{
    AnimationTransitionStartMode StartMode = AnimationTransitionStartMode::Immediate;
    float EarlySeconds = 0.0f;
    float BlendSeconds = 0.0f;
    float TargetStartClipRatio = 0.0f;
    Animator::BlendCurve Curve = Animator::BlendCurve::Linear;
    bool IsCurrentPosePreserved = false;
};

/// アニメーション遷移の既定値と、個別に設定した組み合わせを保持する。
/// 既定値の TargetStartClipRatio は使わず、目標の開始位置はAction側の再生範囲に従う。
class LucianAnimationTransitions final
{
public:
    using State = LucianAnimationState;
    static constexpr const char* kDefaultPath = "assets/settings/lucian_animation_transitions.json";
    const AnimationTransitionSettings& GetDefaults() const { return m_Defaults; }
    bool SetDefaults(const AnimationTransitionSettings& settings);
    std::optional<AnimationTransitionSettings> Find(State fromAnimation, State toAnimation) const;
    bool Set(State fromAnimation, State toAnimation, const AnimationTransitionSettings& settings);
    void Reset(State fromAnimation, State toAnimation) { m_Overrides.erase({fromAnimation, toAnimation}); }
    void ResetAll() { m_Overrides.clear(); }
    /// 設定ファイルの全項目を検証してから置き換える。失敗時は現在の設定を保持する。
    bool Load(const std::string& assetPath, std::string& error);
#if defined(_DEBUG)
    bool Save(const std::string& assetPath, std::string& error) const;
#endif
    static bool IsValid(const AnimationTransitionSettings& settings);
    static const char* GetAnimationStateName(State animationState);

private:
    AnimationTransitionSettings m_Defaults;
    std::map<std::pair<State, State>, AnimationTransitionSettings> m_Overrides;
};
