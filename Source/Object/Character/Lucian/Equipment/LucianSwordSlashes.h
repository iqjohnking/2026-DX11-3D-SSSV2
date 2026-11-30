#pragma once

#include <random>
#include <span>
#include <vector>

#include <SimpleMath.h>

class LucianSword;

// 斬撃一本の剣の向き（度）。開始から終了へ補間する。
struct LucianSwordSlashDefinition
{
    DirectX::SimpleMath::Vector3 StartRotationDegrees{};
    DirectX::SimpleMath::Vector3 EndRotationDegrees{};
};

// 剣の分身を散らす本数と、位置・高さ・長さの範囲。調整値は assets/settings/lucian.json の swordSlashes に置く。
struct LucianSwordSlashSettings
{
    int Count = 0;
    float MinRadius = 0.0f;
    float MaxRadius = 0.0f;
    float MinHeight = 0.0f;
    float MaxHeight = 0.0f;
    float MinSeconds = 0.0f;
    float MaxSeconds = 0.0f;
    float ArcDegrees = 0.0f;
    std::vector<LucianSwordSlashDefinition> Patterns;
};

// 主役の周りに剣の分身を散らして斬る演出。どの動作からでも使える部品で、動作の種類や進度は知らない。
//   Begin で長さを渡して始め、毎フレーム Update で時間を進める。長さが過ぎれば自分で終わる。
//   使う側は、動作が途中で終わるときだけ End を呼ぶ。命中は持たず、ダメージは使う動作が与える。
class LucianSwordSlashes final
{
public:
    void SetSettings(const LucianSwordSlashSettings& settings) { m_Settings = settings; }
    const LucianSwordSlashSettings& GetSettings() const { return m_Settings; }
    // seconds はこの演出全体の長さ。isOriginalSwordHidden は、演出の間、本体の剣を描かず判定も開かないか。
    void Begin(float seconds, bool isOriginalSwordHidden, LucianSword& sword);
    // deltaSeconds は使う動作と同じ時間（ゲーム時間）。0 なら進めず、今の姿勢を保つ。
    void Update(const DirectX::SimpleMath::Matrix& characterWorld, float deltaSeconds, LucianSword& sword);
    void End(LucianSword& sword);
    bool IsActive() const { return !m_Slashes.empty(); }
    bool IsOriginalSwordHidden() const { return IsActive() && m_IsOriginalSwordHidden; }
    // 今描く分身の剣の姿勢（拡縮を含まないワールド）。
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
    LucianSwordSlashSettings m_Settings{};
    std::vector<Slash> m_Slashes;
    std::vector<DirectX::SimpleMath::Matrix> m_ActivePoses;
    std::mt19937 m_Random{std::random_device{}()};
    float m_TotalSeconds = 0.0f;
    float m_ElapsedSeconds = 0.0f;
    bool m_IsOriginalSwordHidden = false;
};
