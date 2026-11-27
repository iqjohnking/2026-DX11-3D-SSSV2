#pragma once

#include <string>

// 一種類の角色が残す凹み。半径などはワールド単位（m）。足の位置は追わず、移動経路の中心に押す。
struct FootprintStepSettings
{
    // 歩きの小さな凹みの半径と、一つ残す間隔。
    float Radius = 0.12f;
    // 凹みと縁の強さ 0〜1。深さそのものは FootprintSettings::Depth を掛ける。
    float Strength = 1.0f;
    float StepSpacing = 0.7f;
    // 歩き（水平速度が WalkSpeed 以下）は足を前へ伸ばして踏むため、凹みを進む向きへ WalkLead だけ前に押す。
    float WalkSpeed = 2.0f;
    float WalkLead = 0.35f;
    // この水平速度以上は滑り（衝刺・ノックバック）として、大きな凹みを密に連ねて溝にする。
    float SlideSpeed = 10.5f;
    float SlideRadius = 0.3f;
    float SlideSpacing = 0.12f;
    // 着地の凹みは Radius にこの倍率を掛ける。
    float LandingScale = 1.6f;
};

// 足跡の地図と見た目。assets/settings/footprints.json から読む。
struct FootprintSettings
{
    // 玩家を中心に足跡を覚えておく正方形の一辺。外へ出た足跡は消える。
    float WindowSize = 32.0f;
    // 足跡が見えなくなるまでの秒数（2% まで薄れる）。
    float FadeSeconds = 30.0f;
    // 凹みの深さと縁の高さ。陰影の強さを決め、地形の形や当たり判定は変えない。
    float Depth = 0.05f;
    float RimHeight = 0.025f;
    // 凹みの底を暗くする割合。
    float Darken = 0.12f;
    FootprintStepSettings Player;
    FootprintStepSettings Enemy{0.2f, 1.0f, 1.0f, 0.0f, 0.0f, 3.5f, 0.45f, 0.15f, 1.4f};
};

namespace FootprintSettingsLoader
{
    bool Load(FootprintSettings& outSettings, std::string& message);
}
