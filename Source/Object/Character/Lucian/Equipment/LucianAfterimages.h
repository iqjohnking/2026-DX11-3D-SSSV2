#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include <SimpleMath.h>

#include "Graphics/Material/ModelAppearance.h"
#include "Graphics/Animation/SkinningPalette.h"
#include "Object/ObjectBase.h"

class Shader;
class SkinnedModel;

// 精密回避の残像。調整値は assets/settings/lucian.json の afterimage に置く。
struct LucianAfterimageSettings
{
    // 正規化した時間と距離を表すベジェ曲線の制御点。
    DirectX::SimpleMath::Vector2 LaunchControl{};
    DirectX::SimpleMath::Vector2 BrakeControl{};
    // 飛び出す距離（ワールド単位）。
    float Distance = 0.0f;
    // 飛行・静止・消失の秒数。精密回避のスロー倍率を掛けずに進める。
    float FlightSeconds = 0.0f;
    float HoldSeconds = 0.0f;
    float FadeSeconds = 0.0f;
    // 開始時の不透明度（本体色と外輪郭の両方）。静止が終わってから線形に 0 へ向かう。
    float StartAlpha = 0.0f;
    // 面（本体）のリニア RGB。貼圖の色は使わず、この単色を簡易の陰影で塗る。
    DirectX::SimpleMath::Vector3 BodyColor{1.0f, 1.0f, 1.0f};
    // 外輪郭のリニア RGB。
    DirectX::SimpleMath::Vector3 OutlineColor{1.0f, 1.0f, 1.0f};
    // 外輪郭の太さの倍率。1 で主役の外輪郭と同じ太さ。
    float OutlineWidthScale = 1.0f;
};

// 主役の姿勢をそのまま借りた残像を、前後左右へ飛ばして描く。動作の種類や進度は知らない。
//   Begin で始め、毎フレーム SetPose で主役の最新の姿勢を渡す。長さが過ぎれば自分で終わる。
//   動作が変わっても止めない（寿命は独立）。死亡・場面の終わりでだけ Clear する。
class LucianAfterimages final : public ObjectBase
{
public:
    static constexpr std::size_t kCount = 4;
    bool Initialize(std::shared_ptr<const SkinnedModel> model, const LucianAfterimageSettings& settings, std::string& error);
    // forward は水平な単位ベクトル。前・後・左・右はこの向きを基準にする。
    void Begin(const DirectX::SimpleMath::Matrix& modelWorld, const DirectX::SimpleMath::Vector3& forward);
#if defined(_DEBUG)
    const LucianAfterimageSettings& GetSettings() const { return m_Settings; }
    void SetPlaybackSettings(const LucianAfterimageSettings& settings)
    {
        m_Settings.Distance = settings.Distance;
        m_Settings.FlightSeconds = settings.FlightSeconds;
        m_Settings.HoldSeconds = settings.HoldSeconds;
        m_Settings.FadeSeconds = settings.FadeSeconds;
        m_Settings.LaunchControl = settings.LaunchControl;
        m_Settings.BrakeControl = settings.BrakeControl;
    }
#endif
    void Clear() { m_IsPlaying = false; }
    bool IsPlaying() const { return m_IsPlaying; }
    // 飛行中と消える間は主役の姿勢を写し、静止中は姿勢を保つ。
    // outline は主役の外輪郭設定。太さだけ借り、色は設定の outlineColor に置き換える。
    void SetPose(const DirectX::SimpleMath::Matrix& modelWorld, const std::vector<DirectX::SimpleMath::Matrix>& bones, const OutlineSettings& outline);
    void UpdateFrame(float gameDeltaTime, float realDeltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }
    // 描画が使う共用素材を先に読む。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);

private:
    LucianAfterimageSettings m_Settings{};
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    SkinningPalette m_Palette;
    ModelAppearance m_Appearance;
    std::array<DirectX::SimpleMath::Vector3, kCount> m_Directions{};
    std::vector<DirectX::SimpleMath::Matrix> m_Bones;
    DirectX::SimpleMath::Matrix m_ModelWorld = DirectX::SimpleMath::Matrix::Identity;
    // 始めた位置の水平座標。高さは主役に合わせる。
    DirectX::SimpleMath::Vector3 m_Anchor{};
    float m_ElapsedSeconds = 0.0f;
    bool m_IsPlaying = false;
};
