#pragma once

/*
アニメーション遷移の時間設定：From（現在のアニメーション A）→ To（目標のアニメーション B）

■ 時間の単位と秒数への換算
    0～1 の値は、各アニメーションの全クリップに対する再生位置を表す。0.3 は 30%。
    GetFullClipSeconds(state) は、クリップの長さを PlaybackSpeed で割った実再生秒数。
    開始位置の秒数 = 対象クリップの実再生秒数 × 正規化位置。
    PlaybackSpeed を変えると換算秒数は変わるが、指定した再生位置の割合は変わらない。

■ ExitClipRatio：A のどこで遷移を開始するか（JSON: exitClipRatio、UI: Exit Clip Ratio）
    A の全クリップに対する 0～1 の位置。B の開始位置やブレンド時間ではない。
    UI の Source exit 秒数 = GetFullClipSeconds(A) × ExitClipRatio。
    動作側の DurationSeconds 上限に対する割合ではない。Early の出口は動作終了より前に置く。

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

■ StartMode：上記の出口を使う方法
    正式な遷移は常に動作側が要求した時点で始まる。遷移設定で開始を遅らせることはない。
    Immediate：先行表示をしない。ExitClipRatio は使わない。
    EarlyExit（JSON は "EarlyExitTime"）：次の候補が分かり、A が出口に達したら、表示専用の B を先に混ぜる。
        正式動作の時計・攻撃イベント・収刀終了・入力解放は元の規則で進む。
        表示が収刀や次の攻撃になっても、正式な攻撃判定が残る場合がある。
        正式に B へ移る時、先行表示済みの姿勢は巻き戻さない。表示時刻と正式時刻は異なり得る。
        プレビュー操作では指定出口まで待つ。実ゲームの動作開始許可を示すものではない。
    BeforeActionEnd（JSON も "BeforeActionEnd"）：A の動作が終わる BlendSeconds 秒前から、表示専用の B を先に混ぜる。
        混合がちょうど動作の終わりで済む。ExitClipRatio は使わない。
        長さが押し方で変わる動作（回避など）用。素材の再生位置では「動作の終わりの手前」を表せないため。
        動作の残り秒数は動作側が渡す。残り秒数が決まらない動作（入力待ちなど）では先行表示しない。
        表示の扱い（正式時計・巻き戻さない等）は EarlyExit と同じ。

■ 換算例（説明用に A = 2.0 秒、B = 1.0 秒と仮定。実際の素材の固定値ではない）
    ExitClipRatio = 0.6：A の 1.2 秒地点が出口。
    TargetStartClipRatio = 0.3：B の 0.3 秒地点から再生。
    BlendSeconds = 0.15：混合に 0.15 秒使う。
    実際の換算秒数は F3 の遷移エディターにある Source exit / Target Start Seconds で確認する。

攻撃イベント、収刀時間と移動キャンセルは LucianActionSettings.h（assets/settings/lucian.json）を参照する。
この設定だけで動作の許可条件と時間は変更しない。
*/

#include <map>
#include <optional>
#include <string>
#include "Graphics/Animation/Animator.h"
#include "Object/Character/Lucian/Animation/LucianAnimationDefinition.h"

enum class AnimationTransitionStartMode { Immediate, EarlyExit, BeforeActionEnd };

// Actionの許可とは分離した、Animation A → B の表示設定。値は設定ファイルが持ち、ここは中性値だけを置く。
struct AnimationTransitionSettings
{
    AnimationTransitionStartMode StartMode = AnimationTransitionStartMode::Immediate;
    float ExitClipRatio = 0.0f;
    float BlendSeconds = 0.0f;
    float TargetStartClipRatio = 0.0f;
    Animator::BlendCurve Curve = Animator::BlendCurve::Linear;
    bool IsCurrentPosePreserved = false;
};

// 全組み合わせの既定値と、既定値と異なる組み合わせを保持する。
// 既定値の TargetStartClipRatio は使わず、目標の開始位置はAction側の再生範囲に従う。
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
    // 設定ファイルの全項目を検証してから置き換える。失敗時は現在の設定を保持する。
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
