#pragma once

#include <map>
#include <string>
#include <vector>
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

/// 十字の攻撃予告に使うテクスチャ、種類別の色、線の寸法と不透明度。
struct AttackWarningUISettings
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
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
    float ConfirmFontSize = 0.0f;
    float ConfirmTopRatio = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
};

/// 敗北表示と選択肢の配置、文字サイズ、通常色と選択色。
struct GameOverUISettings
{
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
    float ItemFontSize = 0.0f;
    float ItemTopRatio = 0.0f;
    float ItemSpacingRatio = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color ItemColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color SelectedItemColor{0.0f, 0.0f, 0.0f, 0.0f};
};

/// ジャスト回避の通知文字の大きさと、画面の高さに対する位置。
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
    // 長押しの割合を示す輪の外周の半径と、内側への太さ。
    float RingRadius = 0.0f;
    float RingThickness = 0.0f;
    DirectX::SimpleMath::Color RingColor{0.0f, 0.0f, 0.0f, 0.0f};
    float RingEmptyOpacity = 0.0f;
    std::string CrossTexture;
    float CrossSize = 0.0f;
    DirectX::SimpleMath::Color CrossColor{0.0f, 0.0f, 0.0f, 0.0f};
    float ShakeSeconds = 0.0f;
    float ShakeDistance = 0.0f;
    float ShakeFrequency = 0.0f;
};

/// 無人機のそばに出す、特殊射撃の再使用までの残り時間。長さは基準解像度のピクセル。
struct DroneCooldownUISettings
{
    std::string DialTexture;
    // 無人機の画面位置から盤の中心までのずれ。右と下が正。
    DirectX::SimpleMath::Vector2 Offset{0.0f, 0.0f};
    float Radius = 0.0f;
    float RingThickness = 0.0f;
    DirectX::SimpleMath::Color RingColor{0.0f, 0.0f, 0.0f, 0.0f};
    float FontSize = 0.0f;
    DirectX::SimpleMath::Color TextColor{0.0f, 0.0f, 0.0f, 0.0f};
};

/// 右下の小地図の大きさ、映す範囲、色。色は表示用の sRGB 値。
struct MinimapUISettings
{
    // 画面の右端・下端から枠までの距離と、一辺の長さ。基準解像度のピクセル。
    float Right = 0.0f;
    float Bottom = 0.0f;
    float Size = 0.0f;
    // 中央から枠までに映す実際の距離と、視野の扇が消えるまでの実際の距離。メートル。
    float WorldRadius = 0.0f;
    float ViewLength = 0.0f;
    // 主役の印の中心から先端まで。基準解像度のピクセル。
    float PlayerSize = 0.0f;
    // 床と、歩ける砂地。床の不透明度は歩ける場所全体に、砂地の不透明度は床の色へ混ぜる割合に使う。
    DirectX::SimpleMath::Color FloorColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color SandColor{0.0f, 0.0f, 0.0f, 0.0f};
    // 入れない場所と、その中の壁や建物。壁の不透明度は入れない場所の色へ重ねる濃さに使う。
    DirectX::SimpleMath::Color BlockedColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color WallColor{0.0f, 0.0f, 0.0f, 0.0f};
    // 塗り分けの境目の線。枠の下地にも使う。
    DirectX::SimpleMath::Color LineColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color ViewColor{0.0f, 0.0f, 0.0f, 0.0f};
    // 枠、計器の点と斜線、主役の印の縁。
    DirectX::SimpleMath::Color FrameColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color PlayerColor{0.0f, 0.0f, 0.0f, 0.0f};
};

/// 演出が出す字卡。長さは基準解像度のピクセル、時間は字卡を出してからの秒数。
/// Slide は画面中央の帯に、字母の画像を右から一つずつ飛び込ませ、止めてから左へ流す。
/// Burst は中央に出した語から、放大しながら淡くなる残影を間隔を空けて出し、最後に本体も放大して淡く消す。
struct BannerUISettings
{
    enum class Style { Slide, Burst };
    Style Type = Style::Slide;
    // 左から並べる字母の画像。高さをそろえて描く。
    std::vector<std::string> Letters;
    float LetterHeight = 0.0f;
    // 止まった時の字母の間隔。負なら重ねる。
    float LetterSpacing = 0.0f;
    // 帯と字母の中心の、画面の高さに対する位置。
    float CenterRatio = 0.5f;
    // Slide はそろってから流れ出すまで、Burst は本体が消え始めるまでの秒数。
    float HoldSeconds = 0.0f;
    // 字母の後ろの帯。Burst は前の字卡の帯を引き継ぐ前提で最初から出し、本体と一緒に消す。
    DirectX::SimpleMath::Color BandColor{0.0f, 0.0f, 0.0f, 0.0f};
    float BandHeightRatio = 0.0f;

    // ===== Burst =====
    // 本体が EchoScale 倍まで放大しながら消える秒数。
    float FadeSeconds = 0.0f;
    // 残影 EchoCount 枚を EchoInterval 秒ごとに出す。各残影は不透明度 EchoAlpha から EchoSeconds かけて EchoScale 倍へ放大しつつ消える。
    int EchoCount = 0;
    float EchoInterval = 0.0f;
    float EchoSeconds = 0.0f;
    float EchoScale = 1.0f;
    float EchoAlpha = 0.0f;

    // ===== Slide =====
    // 字母ごとに LetterDelay 遅れて、止まる位置の EnterDistance + 番号×EnterSpread 右から EnterSeconds かけて減速して止まる。
    float EnterSeconds = 0.0f;
    float LetterDelay = 0.0f;
    float EnterDistance = 0.0f;
    float EnterSpread = 0.0f;
    // 全部そろって止まった後、まとめて ExitDistance 左へ加速して流れる。
    float ExitSeconds = 0.0f;
    float ExitDistance = 0.0f;
    float BandFadeSeconds = 0.0f;
    // 字母が流れ去った後も帯を残す秒数。
    float BandLingerSeconds = 0.0f;
    // 出始めの NoiseSeconds の間、画面に横線の雑訊を NoiseRate 回／秒で置き直す。
    DirectX::SimpleMath::Color NoiseColor{0.0f, 0.0f, 0.0f, 0.0f};
    int NoiseCount = 0;
    float NoiseSeconds = 0.0f;
    float NoiseRate = 0.0f;
    float NoiseThickness = 0.0f;
    float NoiseMinLength = 0.0f;
    float NoiseMaxLength = 0.0f;
};

/// 共通の基準解像度と、各 HUD の外観。調整値の正本は JSON とする。
struct GameUISettings
{
    float ReferenceWidth = 0.0f;
    float ReferenceHeight = 0.0f;
    LockOnUISettings LockOn;
    AttackWarningUISettings AttackWarning;
    HealthUISettings Health;
    VictoryUISettings Victory;
    GameOverUISettings GameOver;
    JustEvadeUISettings JustEvade;
    CutsceneSkipUISettings CutsceneSkip;
    DroneCooldownUISettings DroneCooldown;
    MinimapUISettings Minimap;
    // 鍵は演出の showBanner が指す名前。
    std::map<std::string, BannerUISettings> Banners;
};
