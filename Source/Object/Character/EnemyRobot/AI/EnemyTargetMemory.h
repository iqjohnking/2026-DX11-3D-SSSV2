#pragma once

#include <optional>
#include <SimpleMath.h>

/// 標的を最後に見た位置を、見失ってからしばらく覚えておく。経路は探さず、AI はその位置へ直接向かう。
class EnemyTargetMemory final
{
public:
    void Remember(const DirectX::SimpleMath::Vector3& position)
    {
        m_Position = position;
        m_RemainingSeconds = kChaseSeconds;
    }
    /// 見失っている間に毎回呼ぶ。追う位置を返し、時間切れなら空。
    std::optional<DirectX::SimpleMath::Vector3> Chase(float deltaTime)
    {
        m_RemainingSeconds -= deltaTime;
        if (m_RemainingSeconds <= 0.0f)
        {
            m_Position.reset();
        }
        return m_Position;
    }
    void Forget() { m_Position.reset(); }

private:
    static constexpr float kChaseSeconds = 5.0f;
    std::optional<DirectX::SimpleMath::Vector3> m_Position;
    float m_RemainingSeconds = 0.0f;
};
