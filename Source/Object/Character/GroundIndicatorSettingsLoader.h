#pragma once

#include <string>
#include <SimpleMath.h>

/// 着地点表示と二段ジャンプの円の見た目と表示条件。距離はワールド単位。
/// 二つの表示で貼図と色を揃えるため、調整値は assets/settings/ground_indicator.json 一つに置く。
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

/// プレイヤーの真下を示す画像と、地面検索・表示の条件を読み込む。
namespace GroundIndicatorSettingsLoader
{
    /// 着地点表示と二段ジャンプの円で使う設定を読む。
    bool Load(PlayerGroundIndicatorSettings& outSettings, std::string& error);
}
