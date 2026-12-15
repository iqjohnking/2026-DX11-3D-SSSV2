#pragma once

#include <random>
#include <span>
#include <vector>

#include <SimpleMath.h>

class LucianSword;

/// 斬撃一本の剣の向き（度）。開始から終了へ補間する。
struct LucianPhantomSwordDefinition
{
    DirectX::SimpleMath::Vector3 StartRotationDegrees{};
    DirectX::SimpleMath::Vector3 EndRotationDegrees{};
};

/// 剣の分身を散らす本数と、位置・高さ・長さの範囲。調整値は assets/settings/lucian.json の phantomSwords に置く。
struct LucianPhantomSwordSettings
{
    int Count = 0;
    float MinRadius = 0.0f;
    float MaxRadius = 0.0f;
    float MinHeight = 0.0f;
    float MaxHeight = 0.0f;
    float MinSeconds = 0.0f;
    float MaxSeconds = 0.0f;
    float ArcDegrees = 0.0f;
    std::vector<LucianPhantomSwordDefinition> Patterns;
};

/// 主役の周りに剣の分身と軌跡を描くための演出。Begin で始め、Update で長さを過ぎると終わる。
/// 動作側で早く終える場合は End を呼ぶ。命中とダメージは動作側で扱う。
class LucianPhantomSwords final
{
public:
    void SetSettings(const LucianPhantomSwordSettings& settings) { m_Settings = settings; }
    const LucianPhantomSwordSettings& GetSettings() const { return m_Settings; }
    /// seconds はこの演出全体の長さ。isOriginalSwordHidden は、演出の間、本体の剣を描かず判定も開かないか。
    void Begin(float seconds, bool isOriginalSwordHidden, LucianSword& sword);
    /// ゲーム時間で演出を進め、現在の主役の姿勢を基に分身と軌跡を更新する。deltaSeconds が 0 の場合は演出の時間を進めない。
    void Update(const DirectX::SimpleMath::Matrix& characterWorld, float deltaSeconds, LucianSword& sword);
    void End(LucianSword& sword);
    bool IsActive() const { return !m_Slashes.empty(); }
    bool IsOriginalSwordHidden() const { return IsActive() && m_IsOriginalSwordHidden; }
    /// この更新で描く分身のワールド姿勢。剣のモデル固有の拡縮は描画時に掛ける。
    std::span<const DirectX::SimpleMath::Matrix> GetActivePoses() const { return m_ActivePoses; }

private:
    struct Slash
    {
        float StartSeconds = 0.0f;
        float DurationSeconds = 0.0f;
        float Radius = 0.0f;
        float Height = 0.0f;
        float Angle = 0.0f;
        float ArcRadians = 0.0f;
        DirectX::SimpleMath::Quaternion StartRotation{};
        DirectX::SimpleMath::Quaternion EndRotation{};
    };
    LucianPhantomSwordSettings m_Settings{};
    std::vector<Slash> m_Slashes;
    std::vector<DirectX::SimpleMath::Matrix> m_ActivePoses;
    std::mt19937 m_Random{std::random_device{}()};
    float m_TotalSeconds = 0.0f;
    float m_ElapsedSeconds = 0.0f;
    bool m_IsOriginalSwordHidden = false;
};
