#pragma once

#include <string>

#include "Object/Sprite/SpriteBase.h"

class EnemyManager;
class EnemyRobotBase;

/// 標的に気付いた敵の頭上へ感嘆符を一度出し、出し終えたら近くの仲間に標的の位置を知らせる。出している間、敵は行動を始めない。
/// 知らされた仲間も同じように感嘆符を出す。仲間がさらに知らせるのは、自分で標的を見てから。
/// 対象は EnemyRobotTraits の HasAlertSign が true の敵。外観・動き・知らせる距離は assets/settings/enemy_alert_sign.json。
class EnemyAlertSign final : public SpriteBase
{
public:
    /// enemies は同じ世界の敵。このオブジェクトより長く生存する。
    explicit EnemyAlertSign(EnemyManager& enemies);
    bool Initialize(std::string& error);
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }
    /// 一つで全ての敵の分を描くので、敵の位置では並べられない。地面の表示は必ず感嘆符より奥にあるため、カメラの位置を返して最後に描く。
    DirectX::SimpleMath::Vector3 GetRenderSortPosition() const override;

private:
    // 変形の一段。seconds をかけて、この幅と高さの倍率へ変わる。
    struct Deformation
    {
        float Seconds = 0.0f;
        float WidthScale = 1.0f;
        float HeightScale = 1.0f;
    };
    struct Settings
    {
        std::string TexturePath;
        float Width = 0.0f;
        float Height = 0.0f;
        float HeightAboveHead = 0.0f;
        // 現れて潰れる → 縦に伸びる → 元の大きさへ戻る → 止まる → 消える、の順。
        Deformation Squash;
        Deformation Stretch;
        float SettleSeconds = 0.0f;
        float HoldSeconds = 0.0f;
        float FadeSeconds = 0.0f;
        // 仲間に知らせる水平距離。
        float AllyDistance = 0.0f;
        // 仲間が見失ってからこの秒数までの情報なら、まだ気付いていない敵も気付く。
        float FreshNewsSeconds = 0.0f;
    };

    static bool LoadSettings(Settings& outSettings, std::string& error);
    // 感嘆符を出し、知らせ合える状態か。戦闘を止めている間は出さず、再開すると続きから出す。
    static bool CanJoin(const EnemyRobotBase& enemy);
    void TellAllies(const EnemyRobotBase& informer) const;
    float GetTotalSeconds() const;
    // 感嘆符の幅と高さの倍率。
    DirectX::SimpleMath::Vector2 GetScale(float seconds) const;

    EnemyManager& m_Enemies;
    Settings m_Settings;
};
