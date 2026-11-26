#pragma once

#include <string>

// タイトル・結果・読み込み画面で共用する設定ファイルの内容。
struct SceneFlowData
{
    std::string TitleTexture;
    std::string ResultTexture;
    float TitleArtworkHeightRatio = 1.0f;
    float ResultArtworkHeightRatio = 1.0f;
    std::string BackgroundMusic;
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
