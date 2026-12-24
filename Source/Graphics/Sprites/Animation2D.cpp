#include "Graphics/Sprites/Animation2D.h"

#include <algorithm>
#include <cmath>

// ===== 準備 =====

bool Animation2D::SetSpriteSheet(int columns, int rows, int frameCount)
{
    if (columns <= 0 || rows <= 0 || frameCount <= 0 ||
        static_cast<long long>(columns) * rows < frameCount)
    {
        return false;
    }
    m_Columns = columns;
    m_Rows = rows;
    m_FrameCount = frameCount;
    Stop();
    return true;
}

// ===== 開始 =====

bool Animation2D::Play(float framesPerSecond, bool isLooping)
{
    if (!std::isfinite(framesPerSecond) || framesPerSecond <= 0.0f)
    {
        return false;
    }
    m_FramesPerSecond = framesPerSecond;
    m_IsLooping = isLooping;
    m_CurrentFrame = 0;
    m_FramePosition = 0.0;
    m_IsPlaying = true;
    return true;
}

// ===== 毎フレーム =====

void Animation2D::Update(double deltaSeconds)
{
    if (!m_IsPlaying || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0)
    {
        return;
    }
    const double advancedFrames = deltaSeconds * m_FramesPerSecond;
    if (!std::isfinite(advancedFrames))
    {
        return;
    }
    if (m_IsLooping)
    {
        m_FramePosition = std::fmod(m_FramePosition + std::fmod(advancedFrames, m_FrameCount), m_FrameCount);
    }
    else
    {
        // 最終コマも 1/FPS 秒表示してから止め、最後の画像を維持する。
        m_FramePosition = (std::min)(m_FramePosition + advancedFrames, static_cast<double>(m_FrameCount));
        if (m_FramePosition >= m_FrameCount)
        {
            m_IsPlaying = false;
        }
    }
    m_CurrentFrame = (std::min)(static_cast<int>(m_FramePosition), m_FrameCount - 1);
}

// ===== 終了 =====

void Animation2D::Stop()
{
    m_CurrentFrame = 0;
    m_FramePosition = 0.0;
    m_IsPlaying = false;
}

// ===== 細部 =====

DirectX::SimpleMath::Vector2 Animation2D::GetUvPosition() const
{
    return {static_cast<float>(m_CurrentFrame % m_Columns) / static_cast<float>(m_Columns),
            static_cast<float>(m_CurrentFrame / m_Columns) / static_cast<float>(m_Rows)};
}

DirectX::SimpleMath::Vector2 Animation2D::GetUvSize() const
{
    return {1.0f / static_cast<float>(m_Columns), 1.0f / static_cast<float>(m_Rows)};
}
