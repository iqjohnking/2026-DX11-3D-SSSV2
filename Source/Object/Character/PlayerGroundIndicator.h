#pragma once

#include <string>
#include "Object/Sprite/SpriteBase.h"

class CharacterBase;
class CollisionSystem;

// 着地点表示と二段ジャンプの円の見た目と表示条件。距離はワールド単位。
// 二つの表示で貼図と色を揃えるため、調整値は assets/settings/ground_indicator.json 一つに置く。
struct PlayerGroundIndicatorSettings
{
    // 魔法陣の貼図。素材ルートからの相対パス。
    std::string TexturePath;
    float Diameter = 0.0f;
    // 地面から浮かせる距離。
    float SurfaceOffset = 0.0f;
    float RotationRadiansPerSecond = 0.0f;
    // 足元から下へ地面を探す距離と、足元より上で地面とみなす許容差。
    float SearchDepth = 0.0f;
    float SurfaceTolerance = 0.0f;
    // 表示開始だけに使う高さ。表示後は着地するまで維持する。
    float MinimumVisibleHeight = 0.0f;
    float FadeInSeconds = 0.0f;
    float FadeOutSeconds = 0.0f;
    DirectX::SimpleMath::Color Color{};
    // 二段ジャンプの円は足元に固定し、短く現れてから拡大しながら消える。
    float JumpAppearSeconds = 0.0f;
    float JumpLifetimeSeconds = 0.0f;
    float JumpStartDiameter = 0.0f;
    float JumpEndDiameter = 0.0f;
};

// ground_indicator.json を読み、範囲外の値は項目名付きの錯誤にする。DoubleJumpCircles も使う。
bool LoadGroundIndicatorSettings(PlayerGroundIndicatorSettings& outSettings, std::string& error);

// 空中で足元の地面に出す着地点の魔法陣。二段ジャンプの円は DoubleJumpCircles が描く。
class PlayerGroundIndicator final : public SpriteBase
{
public:
    PlayerGroundIndicator(const std::shared_ptr<CharacterBase>& character, const CollisionSystem& collision);
    static std::shared_ptr<const Texture> LoadCircleTexture(std::string& error);
    bool Initialize(const std::shared_ptr<const Texture>& texture, std::string& error);
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }

private:
    // 追跡対象の寿命は延長しない。CollisionSystem は共用インスタンスを参照する。
    std::weak_ptr<CharacterBase> m_Character;
    const CollisionSystem& m_Collision;
    PlayerGroundIndicatorSettings m_Settings{};
    DirectX::SimpleMath::Vector3 m_SurfaceNormal = DirectX::SimpleMath::Vector3::Up;
    float m_Angle = 0.0f;
    bool m_IsSurfacePresent = false;
    // V1 と同じく高さの閾値は表示開始だけに使い、着地するまで表示を維持する。
    bool m_IsShown = false;
    float m_Opacity = 0.0f;
};
