#pragma once

/// 演出ごとの中身。カメラ・キャラクター・物体の操作は各所有者の API を通す。
class CutsceneBase
{
public:
    virtual ~CutsceneBase() = default;
    /// 失敗時は途中まで変えた状態を自分で戻し、false を返す。
    virtual bool Begin() = 0;
    /// 実時間で進め、完了したフレームに true を返す。
    virtual bool Update(float realDeltaTime) = 0;
    /// 完了時も中断時も一度だけ呼ばれる後片付け。
    virtual void End() = 0;
    /// 演出ごとの設定（JSON）で決める。
    virtual bool CanSkip() const = 0;
    /// 演出が最後まで進んだ時に残る結果だけを適用する。戻す処理は End に任せる。
    virtual void Skip() = 0;
    /// スキップ前の暗転中に残りの割合を渡す。remaining は 1 から 0 へ下がり、演出側で音量などに使える。
    virtual void SetSkipFade(float remaining) { (void)remaining; }
};

/// 同時に一つの演出だけを再生する。再生中は Scene が遊びを止め、UpdatePresentation から進める。
/// 演出を借用する。再生が終わるかこのシステムが破棄されるまで、所有者が演出を保持する。
class CutsceneSystem final
{
public:
    CutsceneSystem() = default;
    CutsceneSystem(const CutsceneSystem&) = delete;
    CutsceneSystem& operator=(const CutsceneSystem&) = delete;
    ~CutsceneSystem() { Stop(); }

    /// 演出を借用して開始する。すでに再生中か開始に失敗した場合は false。
    bool Play(CutsceneBase& cutscene)
    {
        if (m_Current || !cutscene.Begin()) return false;
        m_Current = &cutscene;
        return true;
    }

    /// 再生中の演出を進め、このフレームで完了した演出を返す。完了の扱いは呼び出し側が決める。
    const CutsceneBase* Update(float realDeltaTime)
    {
        CutsceneBase* cutscene = m_Current;
        if (!cutscene || !cutscene->Update(realDeltaTime)) return nullptr;

        m_Current = nullptr;
        cutscene->End();
        return cutscene;
    }

    /// 最後まで進んだ結果にして終える。完了として扱うため、飛ばした演出を返す。
    const CutsceneBase* Skip()
    {
        CutsceneBase* cutscene = m_Current;
        if (!cutscene || !cutscene->CanSkip()) return nullptr;

        m_Current = nullptr;
        cutscene->Skip();
        cutscene->End();
        return cutscene;
    }

    /// 場面切り替えなどで途中終了させる。完了としては扱わない。
    void Stop()
    {
        CutsceneBase* cutscene = m_Current;
        m_Current = nullptr;
        if (cutscene)
        {
            cutscene->End();
        }
    }

    void SetSkipFade(float remaining)
    {
        if (m_Current)
        {
            m_Current->SetSkipFade(remaining);
        }
    }

    bool IsPlaying() const { return m_Current != nullptr; }
    bool CanSkip() const { return m_Current && m_Current->CanSkip(); }

private:
    CutsceneBase* m_Current = nullptr;
};
