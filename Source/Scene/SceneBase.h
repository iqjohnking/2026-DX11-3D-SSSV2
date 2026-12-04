#pragma once

#include "Scene/SceneName.h"
#include "Graphics/Settings/LightingSettings.h"
#include "Scene/LightingBlender.h"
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
    // false の間はポーズメニューを開かない。
    virtual bool CanPause() const { return true; }
    virtual void UpdatePresentation(Game& game, float realDeltaTime) { (void)game; (void)realDeltaTime; }
    // Game が後処理後の UI 描画段階で呼ぶ。文字は既存の文字パスへ提出する。
    virtual void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) { (void)game; (void)renderer; (void)camera; (void)input; }
    // 重い素材だけを先に読む。世界のオブジェクトやカメラは Initialize で作る。
    virtual bool IsPreloadRequired() const { return false; }
    virtual bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    // 描画に使う現在の光源と霧（漸変の途中を含む）。直接書き換えた値は、漸変中なら上書きされる。
    DirectionalLightSettings& GetDirectionalLight() { return m_Lighting.GetCurrent().Directional; }
    const DirectionalLightSettings& GetDirectionalLight() const { return m_Lighting.GetCurrent().Directional; }
    ToonSettings& GetToonSettings() { return m_Lighting.GetCurrent().Toon; }
    const ToonSettings& GetToonSettings() const { return m_Lighting.GetCurrent().Toon; }
    const AreaLightingSettings& GetLighting() const { return m_Lighting.GetCurrent(); }

protected:
    SceneBase() = default;
    bool InitializeBackground(const std::string& texturePath, bool isOpaque, std::string& error);
    // 現在の値から target へ seconds 秒で移る。0 以下は即時。
    void BlendLighting(const AreaLightingSettings& target, float seconds) { m_Lighting.BlendTo(target, seconds); }
    void UpdateLightingBlend(float deltaTime) { m_Lighting.Update(deltaTime); }

private:
    bool SetBackgroundLayout(SpriteUI& sprite, float width, float height) const;

    // 場面の設定は場面が持ち、Renderer は描画時の GPU データだけを持つ。
    LightingBlender m_Lighting;
    std::weak_ptr<SpriteUI> m_Background;
    std::weak_ptr<SpriteUI> m_BackgroundFill;
    float m_BackgroundAspectRatio = 1.0f;
};

inline SceneBase::~SceneBase() = default;
