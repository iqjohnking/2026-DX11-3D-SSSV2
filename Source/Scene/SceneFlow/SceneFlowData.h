#pragma once

#include <string>

/// 演出を飛ばす操作の長押し時間と、前後の暗転に使う時間。
struct CutsceneSkipSettings
{
    float HoldSeconds = 0.0f;
    float FadeOutSeconds = 0.0f;
    float BlackSeconds = 0.0f;
    float FadeInSeconds = 0.0f;
};

/// 場面の進行と読み込み画面で使う設定。
struct SceneFlowData
{
    std::string TitleTexture;
    std::string ResultTexture;
    std::string BackgroundMusic;
    float ResultHoldSeconds = 0.0f;
    CutsceneSkipSettings CutsceneSkip;
    std::string LoadingTexture;
    int Columns = 0;
    int Rows = 0;
    int FrameCount = 0;
    int FrameWidth = 0;
    int FrameHeight = 0;
    int PaddingPixels = 0;
    float FramesPerSecond = 0.0f;
    float DisplaySize = 0.0f;
    float ErrorFontSize = 0.0f;
    float ErrorTopRatio = 0.0f;
    std::string ErrorText;
};
