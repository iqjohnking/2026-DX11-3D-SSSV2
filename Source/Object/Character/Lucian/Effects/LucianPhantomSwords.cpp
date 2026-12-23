#include "Object/Character/Lucian/Effects/LucianPhantomSwords.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "Object/Character/Lucian/Equipment/LucianSword.h"

using namespace DirectX::SimpleMath;

namespace
{
    Quaternion MakeRotation(const Vector3& degrees)
    {
        return Quaternion::CreateFromYawPitchRoll(DirectX::XMConvertToRadians(degrees.y),
            DirectX::XMConvertToRadians(degrees.x), DirectX::XMConvertToRadians(degrees.z));
    }
}

void LucianPhantomSwords::Begin(float seconds, bool isOriginalSwordHidden, LucianSword& sword)
{
    End(sword);
    const LucianPhantomSwordSettings& settings = m_Settings;
    if (settings.Count <= 0 || settings.Patterns.empty() || settings.MaxSeconds > seconds) return;

    m_TotalSeconds = seconds;
    m_ElapsedSeconds = 0.0f;
    m_IsOriginalSwordHidden = isOriginalSwordHidden;
    // 本体の剣の軌跡（0 番）を閉じ、分身は 1 番から別の一本として引く。
    sword.EndTrail(0);
    std::vector<int> sectors(static_cast<std::size_t>(settings.Count));
    std::iota(sectors.begin(), sectors.end(), 0);
    std::shuffle(sectors.begin(), sectors.end(), m_Random);
    std::vector<std::size_t> patterns(settings.Patterns.size());
    std::iota(patterns.begin(), patterns.end(), std::size_t{0});
    std::shuffle(patterns.begin(), patterns.end(), m_Random);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int index = 0; index < settings.Count; ++index)
    {
        // 全方位を一度ずつ使い、各区画内の位置・高さ・開始時刻を毎回変える。
        Slash slash;
        slash.StartSeconds = (seconds - settings.MaxSeconds) * (static_cast<float>(index) + unit(m_Random)) / static_cast<float>(settings.Count);
        slash.DurationSeconds = settings.MinSeconds + (settings.MaxSeconds - settings.MinSeconds) * unit(m_Random);
        slash.Radius = settings.MinRadius + (settings.MaxRadius - settings.MinRadius) * unit(m_Random);
        slash.Height = settings.MinHeight + (settings.MaxHeight - settings.MinHeight) * unit(m_Random);
        slash.Angle = DirectX::XM_2PI * (static_cast<float>(sectors[static_cast<std::size_t>(index)]) + unit(m_Random)) / static_cast<float>(settings.Count);
        slash.ArcRadians = DirectX::XMConvertToRadians(settings.ArcDegrees);
        if (index > 0 && static_cast<std::size_t>(index) % patterns.size() == 0)
        {
            std::shuffle(patterns.begin(), patterns.end(), m_Random);
        }
        const LucianPhantomSwordDefinition& pattern = settings.Patterns[patterns[static_cast<std::size_t>(index) % patterns.size()]];
        slash.StartRotation = MakeRotation(pattern.StartRotationDegrees);
        slash.EndRotation = MakeRotation(pattern.EndRotationDegrees);
        m_Slashes.push_back(slash);
    }
}

void LucianPhantomSwords::Update(const Matrix& characterWorld, float deltaSeconds, LucianSword& sword)
{
    if (!IsActive()) return;

    m_ElapsedSeconds += std::isfinite(deltaSeconds) ? std::max(deltaSeconds, 0.0f) : 0.0f;
    if (m_ElapsedSeconds >= m_TotalSeconds)
    {
        End(sword);
        return;
    }
    m_ActivePoses.clear();
    for (std::size_t index = 0; index < m_Slashes.size(); ++index)
    {
        const Slash& slash = m_Slashes[index];
        const std::uint64_t streamId = index + 1;
        const float time = (m_ElapsedSeconds - slash.StartSeconds) / slash.DurationSeconds;
        if (time < 0.0f || time > 1.0f)
        {
            sword.EndTrail(streamId);
            continue;
        }
        const float progress = time * time * (3.0f - 2.0f * time);
        const float angle = slash.Angle + (progress - 0.5f) * slash.ArcRadians;
        const Vector3 offset(std::sin(angle) * slash.Radius, slash.Height, std::cos(angle) * slash.Radius);
        const Matrix pose = Matrix::CreateFromQuaternion(Quaternion::Slerp(slash.StartRotation, slash.EndRotation, progress)) *
            Matrix::CreateRotationY(slash.Angle) * Matrix::CreateTranslation(offset) * characterWorld;
        m_ActivePoses.push_back(pose);
        sword.AddTrailSample(pose, m_ElapsedSeconds - slash.StartSeconds, streamId);
    }
}

void LucianPhantomSwords::End(LucianSword& sword)
{
    for (std::size_t index = 0; index < m_Slashes.size(); ++index)
    {
        sword.EndTrail(index + 1);
    }
    m_Slashes.clear();
    m_ActivePoses.clear();
    m_IsOriginalSwordHidden = false;
}
