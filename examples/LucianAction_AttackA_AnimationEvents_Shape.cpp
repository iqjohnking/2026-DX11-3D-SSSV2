// 構造確認用の草案。正式なゲーム・プロジェクト・ビルドには接続しない。
// 動作とアニメーションの責任を分け、イベントによる編集は残す例。
// 下の再生・剣・演出 API は説明用の宣言であり、既存 API の置換ではない。
// 既存の入力、移動、連段、取消条件は前の草案のまま。この例では再設計しない。
//
// 読む順序:
//   1. 素材に置くイベント
//   2. 再生側が返す通知
//   3. A の開始・イベント処理・終了
//   4. キャラクター側の受け渡し

#include <array>
#include <cstdint>
#include <span>

namespace AttackAAnimationEventsShape
{
    // ===== 1. アニメーション素材に置くイベント =====
    enum class AnimationEventName
    {
        HitboxOn,
        HitboxOff,
        SlashEffect
    };

    struct AnimationEventMarker
    {
        float NormalizedTime;
        AnimationEventName Name;
    };

    // 時刻は説明用。実際には編集画面で剣の姿勢を見ながら配置する。
    // ダメージ値・取消条件・連段先は、この素材データには書かない。
    constexpr std::array kAttackAEventMarkers
    {
        AnimationEventMarker{0.18f, AnimationEventName::HitboxOn},
        AnimationEventMarker{0.22f, AnimationEventName::SlashEffect},
        AnimationEventMarker{0.42f, AnimationEventName::HitboxOff}
    };

    // ===== 2. 再生側は「何が起きたか」だけを返す =====
    using PlaybackId = std::uint64_t;

    enum class PlaybackNoticeKind
    {
        Event,
        Finished
    };

    struct PlaybackNotice
    {
        PlaybackId SourcePlayback;
        PlaybackNoticeKind Kind;
        AnimationEventName EventName{};
    };

    class AnimationPlaybackExample
    {
    public:
        // 開始ごとに異なる Id を返す。同じ A の再実行でも前回と区別する。
        PlaybackId PlayAttackA(std::span<const AnimationEventMarker> markers);
        void Update(float deltaTime);
        std::span<const PlaybackNotice> GetNotices() const;
    };

    // 再生側の契約:
    //   - 前回位置から今回位置までに通過したイベントを、時刻順に一度ずつ返す。
    //   - 大きい deltaTime で On / Off を両方通過した場合も、両方を順に返す。
    //   - Finished は素材のイベントではなく、再生終了時の自動通知。
    //   - 表示用の先行ブレンドは通知を出さず、正式な再生だけが通知を出す。
    //   - 剣の判定、ダメージ、次の動作を再生側から直接操作しない。

    class SwordExample
    {
    public:
        // 既存の剣 Collider を有効化する。判定形状の作成・更新は剣側の責任。
        // 一振りの間は同じ対象への重複命中を避け、次の On で命中履歴を初期化する。
        void EnableAttackHitbox(float damage);
        void DisableAttackHitbox();
    };

    class EffectsExample
    {
    public:
        void SpawnSwordSlash();
    };

    // ===== 3. A のルールは A の中で読む =====
    class AttackAExample
    {
    public:
        AttackAExample(AnimationPlaybackExample& animation, SwordExample& sword,
            EffectsExample& effects)
            : m_Animation(animation), m_Sword(sword), m_Effects(effects)
        {
        }

        // 開始条件を満たし、待機中の要求が正式に実行される時に呼ぶ。
        // 要求を保存しただけの Pending 段階では呼ばない。
        void Enter(float damage)
        {
            m_Sword.DisableAttackHitbox();
            m_Damage = damage;
            m_PlaybackId = m_Animation.PlayAttackA(kAttackAEventMarkers);
            m_IsActive = true;
        }

        void OnAnimationEvent(const PlaybackNotice& notice)
        {
            // 取消済みの A、前回の A、別の動作から届いた通知は使わない。
            if (!m_IsActive || notice.SourcePlayback != m_PlaybackId)
                return;
            if (notice.Kind != PlaybackNoticeKind::Event)
                return;

            switch (notice.EventName)
            {
            case AnimationEventName::HitboxOn:
                m_Sword.EnableAttackHitbox(m_Damage);
                break;

            case AnimationEventName::HitboxOff:
                m_Sword.DisableAttackHitbox();
                break;

            case AnimationEventName::SlashEffect:
                m_Effects.SpawnSwordSlash();
                break;
            }
        }

        bool IsOwnPlaybackFinished(const PlaybackNotice& notice) const
        {
            return m_IsActive && notice.SourcePlayback == m_PlaybackId &&
                notice.Kind == PlaybackNoticeKind::Finished;
        }

        // 自然終了、連段、許可済みの回避、被弾、死亡のどれでも必ず通る。
        void Exit()
        {
            m_IsActive = false;
            m_Sword.DisableAttackHitbox();
        }

    private:
        AnimationPlaybackExample& m_Animation;
        SwordExample& m_Sword;
        EffectsExample& m_Effects;
        PlaybackId m_PlaybackId = 0;
        float m_Damage = 0.0f;
        bool m_IsActive = false;
    };

    // 既存の動作処理への接続点。先行入力・連段を優先し、なければ A 収刀を要求する。
    // 切替が実際に成立する時に Exit() を呼び、次の動作へ Enter() する。
    // 実装は前の草案に対応するため、ここでは宣言だけにする。
    void ResolveAttackAFinish(AttackAExample& attackA);

    // ===== 4. キャラクター側は通知を動作へ渡す =====
    void DispatchAttackANotices(AnimationPlaybackExample& animation, AttackAExample& attackA)
    {
        for (const PlaybackNotice& notice : animation.GetNotices())
        {
            attackA.OnAnimationEvent(notice);

            if (attackA.IsOwnPlaybackFinished(notice))
            {
                ResolveAttackAFinish(attackA);
            }
        }
    }

    // 実際に接続する時の順序:
    //   - 現在の入力・動作・物理・アニメーション更新順を保つ。
    //   - 現在の UpdateAnimationEvents の位置で、動作へ通知を渡す。
    //   - 剣の姿勢と判定形状を更新してから、共通 CollisionSystem が命中を調べる。
    //   - 取消条件は動作側で判断する。成立した切替・死亡では必ず Exit() を呼ぶ。
    //   - HitboxOff に届かない取消でも判定は閉じる。Off と Exit の二重解除は許可する。
    //
    // 編集する場所:
    //   判定の開始・終了時刻 → アニメーションのイベント位置。
    //   イベントが行う処理   → AttackAExample::OnAnimationEvent。
    //   ダメージ・開始・連段・取消条件 → 動作の設定と動作コード。
    //   判定形状・追従・命中処理     → 剣と衝突処理。
}
