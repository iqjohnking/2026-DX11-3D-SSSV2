#include "Core/PlayerHitFeedback.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    // 受撃音の最も大きい区間。この間を最大の乱れにし、残りは断続的に弱めていく。
    constexpr float kPeakSeconds = 0.12f;
    // 乱れの形を変える回数。毎フレーム変えるより、信号が飛ぶ感じになる。
    constexpr float kStepsPerSecond = 25.0f;

    float Hash(std::uint32_t value, std::uint32_t salt)
    {
        value = value * 747796405u + salt * 2891336453u + 1u;
        value ^= value >> 16;
        value *= 0x7feb352du;
        value ^= value >> 15;
        value *= 0x846ca68bu;
        value ^= value >> 16;
        return static_cast<float>(value & 0xFFFFFFu) / 16777216.0f;
    }

    struct Envelope
    {
        bool IsPeak = false;
        // 尾の衰え（1 から 0）。峰では 1。
        float Base = 1.0f;
        // 尾で強弱を切り替えた後の強さ。峰では 1。
        float Strength = 1.0f;
        std::uint32_t Step = 0;
    };

    std::optional<Envelope> GetEnvelope(float elapsed, float duration)
    {
        if (elapsed < 0.0f || elapsed >= duration) return std::nullopt;

        Envelope envelope;
        envelope.Step = static_cast<std::uint32_t>(elapsed * kStepsPerSecond);
        envelope.IsPeak = elapsed < kPeakSeconds;
        if (!envelope.IsPeak)
        {
            const float tail = std::clamp((elapsed - kPeakSeconds) / std::max(duration - kPeakSeconds, 1.0e-3f), 0.0f, 1.0f);
            envelope.Base = std::pow(1.0f - tail, 1.5f);
            envelope.Strength = envelope.Base * ((Hash(envelope.Step, 1) > 0.5f) ? 1.0f : 0.3f);
        }
        return envelope;
    }

    float Signed(std::uint32_t step, std::uint32_t salt) { return Hash(step, salt) * 2.0f - 1.0f; }
}

void PlayerHitFeedback::Request(HitStrength strength)
{
    if (strength == HitStrength::None) return;

    const bool isGlitch = strength >= HitStrength::Medium;
    // 乱れの最中の軽い被弾で、小さな揺れへ格下げしない。
    if (s_ElapsedSeconds >= 0.0f && s_IsGlitch && !isGlitch) return;

    s_ElapsedSeconds = 0.0f;
    s_IsGlitch = isGlitch;
}

void PlayerHitFeedback::Tick(float realDeltaTime)
{
    if (s_ElapsedSeconds < 0.0f || !std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;

    s_ElapsedSeconds += realDeltaTime;
    if (s_ElapsedSeconds >= Settings.EffectSeconds)
    {
        Clear();
    }
}

ScreenGlitchParameters PlayerHitFeedback::GetGlitch()
{
    const std::optional<Envelope> envelope = GetEnvelope(s_ElapsedSeconds, Settings.EffectSeconds);
    if (!s_IsGlitch || !envelope) return {};

    const std::uint32_t step = envelope->Step;
    ScreenGlitchParameters glitch;
    // 上下の錯開は峰で必ず、尾ではたまに小さく出す。
    if (envelope->IsPeak || Hash(step, 2) > 0.85f)
    {
        const float tear = Settings.TearStrength * (envelope->IsPeak ? 1.0f : 0.4f * envelope->Base);
        glitch.TearOffsetX = tear * 0.5f * Signed(step, 3);
        glitch.TearOffsetY = tear * ((Hash(step, 4) > 0.5f) ? 1.0f : -1.0f) * (0.5f + 0.5f * Hash(step, 5));
        glitch.TearLine = 0.25f + 0.5f * Hash(step, 6);
    }
    glitch.BandStrength = envelope->IsPeak ? 1.0f : ((Hash(step, 7) > 0.75f) ? 0.5f * envelope->Base : 0.0f);
    glitch.RgbSplit = Settings.RgbSplit * (envelope->IsPeak ? 1.0f : std::max(0.25f * envelope->Base, 0.6f * envelope->Strength));
    glitch.Ghost = envelope->IsPeak ? 0.35f : 0.5f * envelope->Base;
    glitch.Wash = envelope->IsPeak ? 0.5f : 0.35f * envelope->Base;
    glitch.Seed = static_cast<float>(step % 1024u);
    return glitch;
}

DirectX::SimpleMath::Vector2 PlayerHitFeedback::GetHudOffset()
{
    const std::optional<Envelope> envelope = GetEnvelope(s_ElapsedSeconds, Settings.EffectSeconds);
    if (!envelope) return {};

    const float pixels = (s_IsGlitch ? Settings.HudShakePixels : Settings.LightHudShakePixels) * envelope->Strength;
    return {pixels * Signed(envelope->Step, 8), pixels * Signed(envelope->Step, 9)};
}
