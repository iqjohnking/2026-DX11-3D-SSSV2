#pragma once

#include <memory>
#include <optional>
#include <utility>
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobotActionControllerBase;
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
/// 敵ごとに EnemyRobotBase が一つ持ち、どの AI もそれを使う。
class EnemyTargetMemory final
{
public:
    /// どの AI も使う感知。character から標的を見て、見えていれば位置を覚え、標的がいなければ忘れる。
    /// 見つける距離は Walk の detectionRange を使う。targetPosition は生きている敵対の標的の位置。いなければ空。
    EnemyTargetSight Look(const EnemyRobotBase& character, const std::optional<DirectX::SimpleMath::Vector3>& targetPosition);
    /// 仲間が覚えている位置と残り時間を写す。自分の方が長く覚えていれば何もしない。
    /// 残り時間も写すので、互いに知らせ合っても追う時間は延びない。
    void Hear(const EnemyTargetMemory& ally);
    /// 見失っている間に毎回呼ぶ。追う位置を返し、時間切れなら空。
    std::optional<DirectX::SimpleMath::Vector3> Chase(float deltaTime)
    {
        m_RemainingSeconds -= deltaTime;
        if (m_RemainingSeconds <= 0.0f)
        {
            Forget();
        }
        return m_Position;
    }
    void Forget()
    {
        m_Position.reset();
        m_HasSeenTarget = false;
        m_AwareSeconds = 0.0f;
        m_IsNoticePending = false;
    }
    /// 毎フレーム、AI の更新より先に呼ぶ。気付いてからの時間を進める。
    void Advance(float deltaTime)
    {
        if (m_Position)
        {
            m_AwareSeconds += deltaTime;
        }
    }
    /// 気付いてから感嘆符が消えるまでの秒数。0 なら感嘆符を出さず、すぐに行動する。
    void SetAlertSeconds(float seconds) { m_AlertSeconds = seconds; }
    /// 気付いた直後で、感嘆符がまだ出ている。
    bool IsAlerting() const { return m_Position && m_AwareSeconds < m_AlertSeconds; }
    /// 気付いてからの秒数。
    float GetAwareSeconds() const { return m_AwareSeconds; }
    /// 気付くたびに一度だけ true。
    bool ConsumeNotice() { return std::exchange(m_IsNoticePending, false); }
    /// 見えているか、見失ってから追う時間が残っている。
    bool HasTarget() const { return m_Position.has_value(); }
    /// 今覚えている標的を自分で見た。仲間から聞いただけなら false。
    bool HasSeenTarget() const { return m_HasSeenTarget; }
    /// 覚えている位置。覚えていなければ空。
    const std::optional<DirectX::SimpleMath::Vector3>& GetPosition() const { return m_Position; }

private:
    // 覚える。それまで気付いていなければ、ここで気付いたことにする。
    void Remember(const DirectX::SimpleMath::Vector3& position, float remainingSeconds);
    static constexpr float kChaseSeconds = 5.0f;
    std::optional<DirectX::SimpleMath::Vector3> m_Position;
    float m_RemainingSeconds = 0.0f;
    bool m_HasSeenTarget = false;
    float m_AlertSeconds = 0.0f;
    float m_AwareSeconds = 0.0f;
    bool m_IsNoticePending = false;
};

/// 感嘆符が出ている間は、その場で標的の方を向いて待つ。待っている間は true。
/// 感嘆符を出す敵の AI は、感知と撃ちかけの射撃の後、次の行動を選ぶ前に呼ぶ。
bool WaitForAlertSign(const EnemyTargetMemory& memory, EnemyRobotActionControllerBase& action);
