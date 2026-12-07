#pragma once

#include <string>
#include <SimpleMath.h>

/// 対象をロックする時のマーカーの素材、色、サイズと遷移時間。
struct LockOnUISettings
{
    std::string Texture;
    float StartSize = 0.0f;
    float LockedSize = 0.0f;
    float RotationDegrees = 0.0f;
    float AnimationSeconds = 0.0f;
    DirectX::SimpleMath::Color StartColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color LockedColor{0.0f, 0.0f, 0.0f, 0.0f};
};

/// 十字の予告に使うテクスチャ、種類別の色、線の寸法と不透明度。
struct CounterWarningUISettings
{
    std::string Texture;
    DirectX::SimpleMath::Color JustEvadeColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color JustParryColor{0.0f, 0.0f, 0.0f, 0.0f};
    float StartLength = 0.0f;
    float ThinThickness = 0.0f;
    float PeakThickness = 0.0f;
    float OutwardOffset = 0.0f;
    float Opacity = 1.0f;
};

/// 体力表示の位置、文字サイズと本体・影の色。
struct HealthUISettings
{
    float Left = 0.0f;
    float Top = 0.0f;
    float FontSize = 0.0f;
    float ShadowOffset = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color ShadowColor{0.0f, 0.0f, 0.0f, 0.0f};
};

/// 勝利表示と確認操作の提示の文字サイズ、画面上の配置、色。
struct VictoryUISettings
{
    std::string Text;
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
    float ConfirmFontSize = 0.0f;
    float ConfirmTopRatio = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
};

/// 敗北表示と選択肢の配置、文字サイズ、通常色と選択色。
struct GameOverUISettings
{
    std::string Text;
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
    float ItemFontSize = 0.0f;
    float ItemTopRatio = 0.0f;
    float ItemSpacingRatio = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color ItemColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color SelectedItemColor{0.0f, 0.0f, 0.0f, 0.0f};
};

/// 精密回避の通知文字の大きさと、画面の高さに対する位置。
struct JustEvadeUISettings
{
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
};

/// スキップ操作の案内を表示する時間と、右下に出す案内の外観。位置と大きさは基準解像度で指定する。
struct CutsceneSkipUISettings
{
    // 最後の入力から提示を出しておく秒数と、消える時の秒数。
    float PromptSeconds = 0.0f;
    float PromptFadeSeconds = 0.0f;
    // 画面の右端・下端からアイコン中心までの距離。
    float Right = 0.0f;
    float Bottom = 0.0f;
    float IconSize = 0.0f;
    float FontSize = 0.0f;
    float TextGap = 0.0f;
    DirectX::SimpleMath::Color TextColor{0.0f, 0.0f, 0.0f, 0.0f};
    std::string DotTexture;
    int RingDotCount = 0;
    float RingRadius = 0.0f;
    float RingDotSize = 0.0f;
    DirectX::SimpleMath::Color RingColor{0.0f, 0.0f, 0.0f, 0.0f};
    float RingEmptyOpacity = 0.0f;
    std::string CrossTexture;
    float CrossSize = 0.0f;
    DirectX::SimpleMath::Color CrossColor{0.0f, 0.0f, 0.0f, 0.0f};
    float ShakeSeconds = 0.0f;
    float ShakeDistance = 0.0f;
    float ShakeFrequency = 0.0f;
};

/// 共通の基準解像度と、各 HUD の外観。調整値の正本は JSON とする。
struct GameUISettings
{
    float ReferenceWidth = 0.0f;
    float ReferenceHeight = 0.0f;
    LockOnUISettings LockOn;
    CounterWarningUISettings CounterWarning;
    HealthUISettings Health;
    VictoryUISettings Victory;
    GameOverUISettings GameOver;
    JustEvadeUISettings JustEvade;
    CutsceneSkipUISettings CutsceneSkip;
};
