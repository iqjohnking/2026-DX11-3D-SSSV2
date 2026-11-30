#pragma once

#include "Scene/SceneName.h"
#include "Scene/SceneLightingSettings.h"
#include "Scene/Stage/Area/AreaSettings.h"
#include <string>
#include <atomic>
#include <memory>
#include <optional>
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"

class Game;
class Renderer;
class Camera;
class InputActions;
class SpriteUI;
class Texture;

// 場面の初期配置と遷移条件を担当し、オブジェクトと各システムは Game が管理する。
class SceneBase
{
public:
    virtual ~SceneBase() = 0;
    SceneBase(const SceneBase&) = delete;
    SceneBase& operator=(const SceneBase&) = delete;

    virtual SceneName GetName() const = 0;
    virtual std::optional<DirectX::SimpleMath::Color> GetBackgroundColor() const { return std::nullopt; }
    virtual const Texture* GetSkyboxTexture() const { return nullptr; }
    virtual std::optional<DistanceFogSettings> GetDistanceFog() const { return std::nullopt; }
    virtual std::optional<DustVeilSettings> GetDustVeil() const { return std::nullopt; }
    // 足跡を描く地形がある場面か。false の場面では Game が足跡の更新と描画を省く。
    virtual bool HasFootprintTerrain() const { return false; }
    virtual bool IsFootprintDrawingEnabled() const { return false; }
    // 派生 Scene は自身の配置を読み込む。光源は関卡配置の profile が正式な設定元。
    virtual bool Initialize(Game& game, std::string& error);
    virtual void Update(Game& game, float deltaTime);
    // UI の演出はゲーム時間倍率の影響を受けない。
    virtual void UpdateUI(float realDeltaTime) { (void)realDeltaTime; }
    virtual bool IsGameplayActive() const { return true; }
    virtual void UpdatePresentation(Game& game, float realDeltaTime) { (void)game; (void)realDeltaTime; }
    // Game が後処理後の UI 描画段階で呼ぶ。文字は既存の文字パスへ提出する。
    virtual void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) { (void)game; (void)renderer; (void)camera; (void)input; }
    // 重い素材だけを先に読む。世界のオブジェクトやカメラは Initialize で作る。
    virtual bool IsPreloadRequired() const { return false; }
    virtual bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    DirectionalLightSettings& GetDirectionalLight() { return m_DirectionalLight; }
    const DirectionalLightSettings& GetDirectionalLight() const { return m_DirectionalLight; }
    ToonSettings& GetToonSettings() { return m_ToonSettings; }
    const ToonSettings& GetToonSettings() const { return m_ToonSettings; }
    void ApplyAreaLightingSettings(const AreaLightingSettings& settings)
    {
        m_DirectionalLight = settings.Directional;
        m_ToonSettings = settings.Toon;
    }

protected:
    SceneBase() = default;
    bool InitializeBackground(const std::string& texturePath, bool isOpaque, std::string& error);

private:
    bool SetBackgroundLayout(SpriteUI& sprite, float width, float height) const;

    // 場面の設定は場面が持ち、Renderer は描画時の GPU データだけを持つ。
    DirectionalLightSettings m_DirectionalLight;
    ToonSettings m_ToonSettings;
    std::weak_ptr<SpriteUI> m_Background;
    std::weak_ptr<SpriteUI> m_BackgroundFill;
    float m_BackgroundAspectRatio = 1.0f;
};

inline SceneBase::~SceneBase() = default;
