#pragma once

#include <memory>
#include <optional>
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobotBase;

/// このフレームの標的の見え方。どの AI の感知も同じ形で返す。
struct EnemyTargetSight
{
    /// 生きている敵対の標的の位置。いなければ空。
    std::optional<DirectX::SimpleMath::Vector3> Position;
    /// 探知距離と戦闘範囲の中にいる。
    bool IsSeen = false;
    /// 標的への水平の単位方向と距離。Position が空なら 0。
    DirectX::SimpleMath::Vector3 Direction{};
    float Distance = 0.0f;
};

/// 標的のどこを位置として使うか。Feet は足元、BodyCenter は体の中央。
enum class EnemyTargetPoint { Feet, BodyCenter };

/// 生きている敵対の標的の位置。いなければ空。どの AI もこの判定で標的を選ぶ。
std::optional<DirectX::SimpleMath::Vector3> FindEnemyTargetPosition(const EnemyRobotBase& character,
    const std::weak_ptr<CharacterBase>& target, EnemyTargetPoint point);

/// 標的を最後に見た位置を、見失ってからしばらく覚えておく。経路は探さず、AI はその位置へ直接向かう。
class EnemyTargetMemory final
{
public:
    /// どの AI も使う感知。character から標的を見て、見えていれば位置を覚え、標的がいなければ忘れる。
    /// 見つける距離は Walk の detectionRange を使う。targetPosition は生きている敵対の標的の位置。いなければ空。
    EnemyTargetSight Look(const EnemyRobotBase& character, const std::optional<DirectX::SimpleMath::Vector3>& targetPosition);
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
    /// 見えているか、見失ってから追う時間が残っている。
    bool HasTarget() const { return m_Position.has_value(); }

private:
    static constexpr float kChaseSeconds = 5.0f;
    std::optional<DirectX::SimpleMath::Vector3> m_Position;
    float m_RemainingSeconds = 0.0f;
};
