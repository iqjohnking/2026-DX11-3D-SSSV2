#pragma once

/// キャラクターの種類ごとの足跡設定。半径などの長さはワールド単位。骨は追跡せず、接地や移動の位置から足跡を付ける。
struct FootprintStepSettings
{
    // 歩きの小さな凹みの半径と、一つ残す間隔。主役（player）は足音の瞬間に押すため間隔を持たず 0。
    float Radius = 0.0f;
    // 凹みと縁の強さ 0〜1。深さそのものは FootprintSettings::Depth を掛ける。
    float Strength = 0.0f;
    float StepSpacing = 0.0f;
    // 歩き（水平速度が WalkSpeed 以下）は足を前へ伸ばして踏むため、凹みを進む向きへ WalkLead だけ前に押す。
    float WalkSpeed = 0.0f;
    float WalkLead = 0.0f;
    // この水平速度以上は滑り（ダッシュ・ノックバック）として、大きな凹みを密に連ねて溝にする。
    float SlideSpeed = 0.0f;
    float SlideRadius = 0.0f;
    float SlideSpacing = 0.0f;
    // 着地の凹みは Radius にこの倍率を掛ける。
    float LandingScale = 0.0f;
};

/// 足跡の地図と見た目。assets/settings/footprints.json から読む。
struct FootprintSettings
{
    // 足跡を使うか。読み込みに成功した時だけ true になり、false の間は足跡の画像も凹みも作らない。
    bool IsEnabled = false;
    // 玩家を中心に足跡を覚えておく正方形の一辺。外へ出た足跡は消える。
    float WindowSize = 0.0f;
    // 足跡が見えなくなるまでの秒数（2% まで薄れる）。
    float FadeSeconds = 0.0f;
    // 凹みの深さと縁の高さ。陰影の強さを決め、地形の形や当たり判定は変えない。
    float Depth = 0.0f;
    float RimHeight = 0.0f;
    // 凹みの底を暗くする割合。
    float Darken = 0.0f;
    FootprintStepSettings Player;
    FootprintStepSettings Enemy;
};
