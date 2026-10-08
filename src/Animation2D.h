#pragma once

#include <SimpleMath.h>

// スプライトシートのコマ番号と再生時間だけを管理する。GPU や場面には依存しない。
class Animation2D final
{
public:
    // 左から右、上から下の順に並ぶコマ。frameCount は列数×行数以下にする。
    bool SetSpriteSheet(int columns, int rows, int frameCount);
    bool Play(float framesPerSecond, bool loop = true);
    void Stop();
    void Pause(bool paused) { m_Paused = paused; }
    bool SetFrame(int frame);
    void Update(double deltaSeconds);

    int GetCurrentFrame() const { return m_CurrentFrame; }
    bool IsPlaying() const { return m_Playing && !m_Paused; }
    bool IsPaused() const { return m_Paused; }
    DirectX::SimpleMath::Vector2 GetUvPosition() const;
    DirectX::SimpleMath::Vector2 GetUvSize() const;

private:
    int m_Columns = 1;
    int m_Rows = 1;
    int m_FrameCount = 1;
    int m_CurrentFrame = 0;
    float m_FramesPerSecond = 12.0f;
    double m_FramePosition = 0.0;
    bool m_Loop = true;
    bool m_Playing = false;
    bool m_Paused = false;
};
