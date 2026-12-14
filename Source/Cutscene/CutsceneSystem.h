#pragma once

#include <SimpleMath.h>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include "Audio/AudioSource.h"
#include "Cutscene/CutsceneDefinition.h"

class Game;
class SceneDefinitionApplier;
class StageMechanismController;

/// 一度に一本の演出を時間軸どおりに再生する。再生中も世界は動き続け、プレイヤーの操作と敵の行動だけを止める。
/// 開始時に弾を消して戦闘を止め、終了時（whenFinished が restore）に BGM・戦闘を演出前へ戻す。
/// カメラは演出前の位置へは戻さず、最後の注視点と主役が一緒に映る通常の追従へ渡す（CameraManager::EndCutscene）。
class CutsceneSystem final
{
public:
    CutsceneSystem() = default;
    CutsceneSystem(const CutsceneSystem&) = delete;
    CutsceneSystem& operator=(const CutsceneSystem&) = delete;
    ~CutsceneSystem() { Stop(); }

    /// 演出が触る世界と配置を借りる。どれも場面が終わるまで生きている。
    /// 扉などの機関は mechanisms を通して動かす。無い場面（標題）では機関の出来事を持つ演出を始めない。
    void Initialize(Game& game, const SceneDefinitionApplier& objects, StageMechanismController* mechanisms = nullptr);
    /// 再生中なら false。機関の出来事の対象が無ければ何も変えずに false。
    /// 開始時刻 0 の出来事が失敗した場合は戻してから false。
    bool Play(const CutsceneDefinition& definition);
    /// 実時間で進め、このフレームで最後まで進んだら true。
    bool Update(float realDeltaTime);
    /// 最後まで進んだ結果にして終える。残る結果（扉・決めポーズ・BGM の下げ）だけ適用し、音は止める。
    bool Skip();
    /// 場面切り替えなどで途中でも終わらせ、終了時と同じく通常の状態へ戻す。終了後に残していた結果と音も消す。
    void Stop();
    /// スキップ前の暗転中、残りの割合（1→0）で演出の音を小さくする。
    void SetSkipFade(float remaining);

    bool IsPlaying() const { return m_IsPlaying; }
    bool CanSkip() const { return m_IsPlaying && m_Definition->IsSkippable; }
    /// 演出の覆い（0〜1）。UI が暗転と重ねて描く。
    float GetOverlayAlpha() const { return m_OverlayAlpha; }
    /// 再生中か、終了後も結果を残している演出。なければ nullptr。
    const CutsceneDefinition* GetDefinition() const { return m_Definition ? &*m_Definition : nullptr; }
    float GetTime() const { return m_Time; }
    /// 再生中の演出が出している字卡の名前（game_ui.json の banners の鍵）。無ければ空。
    std::string_view GetBannerName() const { return m_IsPlaying ? std::string_view(m_BannerName) : std::string_view(); }
    /// 字卡を出してからの秒数。
    float GetBannerElapsed() const { return m_Time - m_BannerStart; }
    /// 演出が出している放射ぼかしの強さ。0 なら描かない。演出は同時に一つしか流れない。
    static float GetBlurStrength() { return s_BlurStrength; }

private:
    struct View
    {
        DirectX::SimpleMath::Vector3 Position;
        DirectX::SimpleMath::Vector3 Target;
        // どちらもラジアン。
        float Fov;
        float Roll;
    };
    // 先頭 count 枚の構図だけで time の視点を求める。前の構図の到達点から次へ移る。
    View EvaluateCamera(std::size_t count, float time, const DirectX::SimpleMath::Vector3& playerPosition) const;
    float EvaluateOverlay(std::size_t count, float time) const;
    void Apply(float time);
    bool FireEvent(const CutsceneEvent& event);
    void Finish();
    void Restore();

    Game* m_Game = nullptr;
    const SceneDefinitionApplier* m_Objects = nullptr;
    StageMechanismController* m_Mechanisms = nullptr;
    std::optional<CutsceneDefinition> m_Definition;
    bool m_IsPlaying = false;
    float m_Time = 0.0f;
    std::size_t m_NextEvent = 0;
    View m_GameplayView{};
    // 「通常の追従へ戻る」構図ごとの到達点。その構図が始まった時に、直前の構図の注視点と主役が一緒に映る位置に決める。
    std::vector<std::optional<View>> m_ReturnViews;
    DirectX::SimpleMath::Matrix m_PlayerWorld;
    // 構図ごとの、開始時の基準の敵のワールド行列。Enemy 以外は使わない。
    std::vector<DirectX::SimpleMath::Matrix> m_ShotWorlds;
    bool m_WasCombatEnabled = true;
    bool m_IsBgmDucked = false;
    bool m_IsMusicClock = false;
    float m_OverlayAlpha = 0.0f;
    std::string m_BannerName;
    float m_BannerStart = 0.0f;
    // 最後に始めた放射ぼかし。秒数 0 なら出していない。
    float m_BlurStart = 0.0f;
    float m_BlurSeconds = 0.0f;
    float m_BlurPeak = 0.0f;
    static inline float s_BlurStrength = 0.0f;
    AudioSource m_Music;
    // AudioSource は移動できないので、追加しても位置の変わらない deque に置く。
    std::deque<AudioSource> m_Sounds;
};
