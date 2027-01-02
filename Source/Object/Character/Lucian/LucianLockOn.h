#pragma once

#include <cstdint>
#include <optional>
#include <SimpleMath.h>

class Camera;
class CharacterBase;
class EnemyManager;

/// ロック対象を選ぶ条件。
struct LucianLockOnSettings
{
    float AcquireDistance = 0.0f;
    float ReleaseDistance = 0.0f;
    float SwitchStickDeadZone = 0.0f;
    // ロック中、この水平距離内の敵へは攻撃の向きをスティックではなく敵へ向ける。
    float AttackAssistDistance = 0.0f;
};

/// ロックオン対象を ID で保存する。照準位置が必要なときに対象を探して有効性を確かめる。
class LucianLockOn final
{
public:
    /// enemies は同じ世界の敵。候補はここから選ぶ。
    LucianLockOn(const CharacterBase& character, const EnemyManager& enemies);
    void SetSettings(const LucianLockOnSettings& settings) { m_Settings = settings; }
    const LucianLockOnSettings& GetSettings() const { return m_Settings; }
    std::uint64_t GetTargetId() const { return m_TargetId; }
    std::optional<DirectX::SimpleMath::Vector3> GetTargetPosition() const;
    std::optional<DirectX::SimpleMath::Vector3> GetCandidatePosition(const Camera* camera) const;
    /// ロック中なら解除する。未ロックなら画面内で中央に最も近い敵を優先し、いなければ画面より少し広い視野内の敵を探す。
    /// 解除または取得に成功したら true。
    bool Toggle(const Camera* camera);
    /// 画面上の単位方向を受け取る。対象が変わらなかった時は false。
    bool ChangeTarget(const DirectX::SimpleMath::Vector2& switchDirection, const Camera* camera);
    /// 画面上で今の対象より右の敵へ移る。右に一体もいなければ下の敵へ移る。isReversed なら左、いなければ上。
    /// 対象が変わらなかった時は false。
    bool ChangeTargetInOrder(bool isReversed, const Camera* camera);
    /// ロック中だけ、対象を target へ移す。未ロックなら何もしない。
    void SwitchTarget(const CharacterBase& target);
    void Clear() { m_TargetId = 0; m_HiddenSeconds = 0.0f; }
    /// 現在の対象が失効した場合に true。対象が死亡または見つからないときは次の候補を探し、距離などの条件を外れた場合と、
    /// カメラから一定時間見えなかった場合は解除する。
    bool Update(const Camera* camera, float deltaTime);

private:
    // 45° 内に候補が無い時だけ使う範囲。反対側の敵へは切り替えない。
    static constexpr float kSwitchFallbackDirectionDot = -0.17364818f; // cos(100°)
    bool IsCandidate(const CharacterBase& targetCharacter, float maxDistance) const;
    // カメラから壁越しの敵は常に外す。sightOrigin があれば、そこから壁越しの敵も外す。
    // switchDirection があるときは、その方向との内積が minDirectionDot 以上の敵だけを切替の候補にする。
    std::uint64_t SelectTarget(const Camera* gameplayCamera, const std::optional<DirectX::SimpleMath::Vector2>& switchDirection = std::nullopt,
        const std::optional<DirectX::SimpleMath::Vector3>& sightOrigin = std::nullopt, float minDirectionDot = kSwitchFallbackDirectionDot) const;
    // Lucian の借用。Lucian の生存中は有効。
    const CharacterBase& m_Character;
    const EnemyManager& m_Enemies;
    LucianLockOnSettings m_Settings{};
    std::uint64_t m_TargetId = 0;
    // 対象がカメラから続けて見えていない秒数。
    float m_HiddenSeconds = 0.0f;
};
