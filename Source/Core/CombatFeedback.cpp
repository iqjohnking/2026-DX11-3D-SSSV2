#include "Core/CombatFeedback.h"

#include <algorithm>
#include <memory>
#include <string>

#include <Windows.h>

#include "Camera/CameraManager.h"
#include "Collision/HitInfo.h"
#include "Core/HitStop.h"
#include "Core/HitStopSettingsLoader.h"
#include "Core/HitVibration.h"
#include "Core/HitVibrationSettingsLoader.h"
#include "Core/JustEvadeFeedback.h"
#include "Core/JustEvadeFeedbackSettingsLoader.h"
#include "Core/PlayerHitFeedback.h"
#include "Core/PlayerHitFeedbackSettingsLoader.h"
#include "Core/SwordKillFeedback.h"
#include "Core/SwordKillFeedbackSettingsLoader.h"
#include "Object/Character/CharacterBase.h"

using DirectX::SimpleMath::Vector2;
using DirectX::SimpleMath::Vector3;

namespace
{
    template<class Settings>
    void LoadOrDisable(bool (*load)(Settings&, std::string&), Settings& settings)
    {
        settings = {};
        std::string message;
        if (!load(settings, message))
        {
            OutputDebugStringA((message + "\n").c_str());
        }
    }
}

// ===== 準備 =====

void CombatFeedback::LoadSettings()
{
    LoadOrDisable(HitStopSettingsLoader::Load, HitStop::Settings);
    LoadOrDisable(HitVibrationSettingsLoader::Load, HitVibration::Settings);
    LoadOrDisable(PlayerHitFeedbackSettingsLoader::Load, PlayerHitFeedback::Settings);
    LoadOrDisable(JustEvadeFeedbackSettingsLoader::Load, JustEvadeFeedback::Settings);
    LoadOrDisable(SwordKillFeedbackSettingsLoader::Load, SwordKillFeedback::Settings);
}

// ===== 出来事 =====

void CombatFeedback::OnHit(const CharacterBase& victim, const HitInfo& hit)
{
    const bool isKill = !victim.IsAlive();
    HitStop::Request(victim.GetFaction(), hit.Attack, isKill);
    HitVibration::Request(victim.GetFaction(), hit.Attack.Strength, isKill);
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (cameras)
    {
        cameras->RequestShake(hit.Attack.Strength);
    }
    if (victim.GetFaction() != CharacterFaction::Ally) return;

    PlayerHitFeedback::Request(hit.Attack.Strength);
    // 倒れた一撃は世界を止め、その間に鏡頭を引きながら視野を狭める。死亡演出は停止が明けてから進む。
    if (isKill)
    {
        const PlayerHitFeedbackSettings& settings = PlayerHitFeedback::Settings;
        HitStop::Hold(settings.DeathStopSeconds);
        if (cameras)
        {
            cameras->StartDollyZoom(settings.DeathStopSeconds, settings.DeathFieldOfViewScale);
        }
    }
}

void CombatFeedback::OnSwordKill(const Vector3& swingDirection)
{
    SwordKillFeedback::Request(swingDirection);
}

void CombatFeedback::OnGuard(bool isJust)
{
    // 被弾の振動と区別するため、敵へ当てた時の振動を使う。
    HitVibration::Request(CharacterFaction::Enemy, isJust ? HitStrength::Heavy : HitStrength::Light, false);
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        cameras->RequestShake(isJust ? HitStrength::Heavy : HitStrength::Medium);
    }
}

void CombatFeedback::OnJustEvade(const Vector3& worldPosition)
{
    JustEvadeFeedback::Request(worldPosition);
}

// ===== 毎フレーム =====

// どの効果も実時間で進め、時間停止とスローの間も続ける。
void CombatFeedback::UpdateBeforeWorld(float realDeltaTime, bool isSlowMotion)
{
    HitVibration::Tick(realDeltaTime);
    JustEvadeFeedback::Tick(realDeltaTime, isSlowMotion);
}

void CombatFeedback::UpdateAfterWorld(float realDeltaTime)
{
    PlayerHitFeedback::Tick(realDeltaTime);
    SwordKillFeedback::Tick(realDeltaTime);
}

bool CombatFeedback::IsWorldStopped()
{
    return HitStop::IsActive();
}

void CombatFeedback::TickWorldStop(float realDeltaTime)
{
    HitStop::Tick(realDeltaTime);
}

// ===== 出力 =====

Vector2 CombatFeedback::GetVibration()
{
    return {HitVibration::GetLowFrequency(), HitVibration::GetHighFrequency()};
}

ScreenGlitchParameters CombatFeedback::GetGlitch()
{
    return PlayerHitFeedback::GetGlitch();
}

RippleParameters CombatFeedback::GetRipple(const Camera& camera, float width, float height)
{
    return JustEvadeFeedback::GetRipple(camera, width, height);
}

float CombatFeedback::GetRadialBlurStrength()
{
    return std::max(SwordKillFeedback::GetBlurStrength(), JustEvadeFeedback::GetBlurStrength());
}

Vector2 CombatFeedback::GetHudOffset(float screenHeight)
{
    return PlayerHitFeedback::GetHudOffset() * (screenHeight / 1080.0f);
}

// ===== 終了 =====

void CombatFeedback::Clear()
{
    HitStop::Clear();
    HitVibration::Clear();
    PlayerHitFeedback::Clear();
    SwordKillFeedback::Clear();
    JustEvadeFeedback::Clear();
}
