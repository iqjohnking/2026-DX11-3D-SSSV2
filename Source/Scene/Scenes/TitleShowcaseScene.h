#pragma once

#include <random>
#include "Scene/SceneBase.h"
#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Scenes/TitleShowcaseSettings.h"
#include "Graphics/UI/PauseMenuRenderer.h"

class LucianCharacter;
class Texture;

// 旧 TitleScene を残し、主役の Action と環回カメラを見せるタイトル。
class TitleShowcaseScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::TitleShowcase; }
    bool IsPreloadRequired() const override { return true; }
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error) override;
    bool Initialize(Game& game, std::string& error) override;
    bool IsGameplayActive() const override { return false; }
    void Update(Game& game, float deltaTime) override;
    void UpdatePresentation(Game& game, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;

private:
    void UpdateLighting(const InputActions& input, float realDeltaTime);
    void ApplyPalette();
    void BeginPerformance(LucianCharacter& player);
    void UpdateCamera(const LucianCharacter& player, float realDeltaTime);
    TitleShowcaseSettings m_Settings;
    PauseMenuRenderer m_OpeningOverlay;
    float m_OpeningElapsedSeconds = 0.0f;
    SceneDefinition m_Definition;
    std::shared_ptr<const Texture> m_GroundIndicatorTexture;
    std::weak_ptr<LucianCharacter> m_Player;
    Transform m_InitialTransform;
    std::mt19937 m_Random;
    std::size_t m_PerformanceIndex = 0;
    std::size_t m_NextActionIndex = 0;
    bool m_HasPerformance = false;
    bool m_IsFadingOut = false;
    float m_ElapsedSeconds = 0.0f;
    float m_FadeOutElapsedSeconds = 0.0f;
    float m_ActionElapsedSeconds = 0.0f;
    float m_OrbitRadians = 0.0f;
    float m_LightYawRadians = 0.0f;
    float m_LightPitchRadians = 0.0f;
    std::size_t m_PaletteIndex = 0;
};
