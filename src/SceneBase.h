#pragma once

#include "SceneName.h"
#include "SceneLightingSettings.h"
#include "AreaLightingSettings.h"
#include <string>

class Game;

// 場面の初期配置と遷移条件を担当し、物件と各システムは Game が管理する。
class SceneBase
{
public:
    virtual ~SceneBase() = 0;
    SceneBase(const SceneBase&) = delete;
    SceneBase& operator=(const SceneBase&) = delete;

    virtual SceneName GetName() const = 0;
    // 派生 Scene は自身の配置を読み込む。光源は関卡配置の profile が正式な設定元。
    virtual bool Initialize(Game& game, std::string& error);
    virtual void Update(Game& game, float deltaTime) { (void)game; (void)deltaTime; }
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

private:
    // 場面の設定は場面が持ち、Renderer は描画時の GPU データだけを持つ。
    DirectionalLightSettings m_DirectionalLight;
    ToonSettings m_ToonSettings;
};

inline SceneBase::~SceneBase() = default;
