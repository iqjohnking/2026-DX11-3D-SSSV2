#pragma once

#include <optional>
#include <utility>
#include <SimpleMath.h>

class EnemyRobotActionControllerBase;
class EnemyRobotBase;

/// このフレームの標的の見え方。どの AI の感知も同じ形で返す。
struct EnemyTargetSight
{
    /// 生きている敵対の標的の位置。いなければ空。
    std::optional<DirectX::SimpleMath::Vector3> Position;
    /// 探知距離の中にいる。まだ気付いていない間は、壁に隠れていない時だけ。
    bool IsSeen = false;
    /// 標的への水平の単位方向と距離。Position が空なら 0。
    DirectX::SimpleMath::Vector3 Direction{};
    float Distance = 0.0f;
};

/// 標的のどこを位置として使うか。Feet は足元、BodyCenter は体の中央。
enum class EnemyTargetPoint { Feet, BodyCenter };

/// character が狙う、生きている敵対の標的の位置。いなければ空。どの AI もこの判定で標的を選ぶ。
std::optional<DirectX::SimpleMath::Vector3> FindEnemyTargetPosition(const EnemyRobotBase& character, EnemyTargetPoint point);

/// 標的を最後に見た位置を、見失ってからしばらく覚えておく。経路は探さず、AI はその位置へ直接向かう。
/// 敵ごとに EnemyRobotBase が一つ持ち、どの AI もそれを使う。
class EnemyTargetMemory final
{
public:
    /// どの AI も使う感知。character から標的を見て、見えていれば位置を覚え、標的がいなければ忘れる。
    /// 見つける距離は Walk の detectionRange を使う。標的が自分の区域の外にいても気付く。
    EnemyTargetSight Look(const EnemyRobotBase& character);
    /// 攻撃を受けた時に呼ぶ。距離や壁に関係なく標的に気付く。
    void NoticeByHit(const EnemyRobotBase& character);
    /// 仲間が覚えている位置と残り時間を写す。自分の残り時間が同じか長ければ何もしない。
    /// 残り時間も写すので、互いに知らせ合っても追う時間は延びない。
    /// まだ気付いていない敵は、仲間が見失ってから freshNewsSeconds より長く経った情報では気付かない。
    /// 仲間は自分の感嘆符が消えてから知らせるので、感嘆符の長さはこれに加える。
    void Hear(const EnemyTargetMemory& ally, float freshNewsSeconds);
    /// 見失っている間に毎回呼ぶ。追う位置を返し、時間切れなら忘れて空を返す。
    std::optional<DirectX::SimpleMath::Vector3> Chase()
    {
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
    /// 戦闘が有効な間、毎フレーム AI の更新より先に呼ぶ。気付いてからの時間と、追う残り時間を進める。
    /// 残り時間は攻撃・被弾・休みの間も減る。忘れるのは Chase なので、その間に見直せば気付き直さずに追い続ける。
    void Advance(float deltaTime)
    {
        if (m_Position)
        {
            m_AwareSeconds += deltaTime;
            m_RemainingSeconds -= deltaTime;
        }
    }
    /// 見失ってから追い続ける秒数。
    void SetChaseSeconds(float seconds) { m_ChaseSeconds = seconds; }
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
    // 標的の足元の位置。仲間と写し合うので、どの AI も足元で覚える。
    std::optional<DirectX::SimpleMath::Vector3> m_Position;
    float m_ChaseSeconds = 0.0f;
    float m_RemainingSeconds = 0.0f;
    bool m_HasSeenTarget = false;
    float m_AlertSeconds = 0.0f;
    float m_AwareSeconds = 0.0f;
    bool m_IsNoticePending = false;
};

/// 感嘆符が出ている間は、その場で標的の方を向いて待つ。待っている間は true。
/// 感嘆符を出す敵の AI は、感知と撃ちかけの射撃の後、次の行動を選ぶ前に呼ぶ。
bool WaitForAlertSign(const EnemyTargetMemory& memory, EnemyRobotActionControllerBase& action);

/// goal へまっすぐ歩き、停止距離まで寄ったら goal の方を向いて待つ。
/// goal が区域の外なら区域の中で一番近い所まで、区域の床が途切れていればその手前まで進む。
void WalkTowardInArea(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
    const DirectX::SimpleMath::Vector3& goal);
/// 標的を向いたまま下がっても、区域に留まれるか。
bool CanWalkBackInArea(const EnemyRobotBase& character, const EnemyTargetSight& sight);
