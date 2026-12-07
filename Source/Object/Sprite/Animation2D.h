#pragma once

#include <SimpleMath.h>

/// スプライトシートのコマ番号と再生時間だけを管理する。GPU や場面には依存しない。
class Animation2D final
{
public:
    /// 左から右、上から下の順に並ぶコマを設定し、再生を最初に戻す。列数・行数・frameCount は正の値で、frameCount は列数×行数以下。
    bool SetSpriteSheet(int columns, int rows, int frameCount);
    bool Play(float framesPerSecond, bool isLooping = true);
    void Stop();
    void Update(double deltaSeconds);

    DirectX::SimpleMath::Vector2 GetUvPosition() const;
    DirectX::SimpleMath::Vector2 GetUvSize() const;

private:
    int m_Columns = 1;
    int m_Rows = 1;
    int m_FrameCount = 1;
    int m_CurrentFrame = 0;
    float m_FramesPerSecond = 12.0f;
    double m_FramePosition = 0.0;
    bool m_IsLooping = true;
    bool m_IsPlaying = false;
};
