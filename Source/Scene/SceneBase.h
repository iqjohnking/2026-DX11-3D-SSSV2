#pragma once

#include "Scene/SceneName.h"
#include "Graphics/Settings/LightingSettings.h"
#include "Scene/LightingBlender.h"
#include <string>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include "Graphics/Passes/PostProcess/FogSettings.h"

class Game;
class Renderer;
class Camera;
class InputActions;
struct SceneDefinition;
struct CutsceneDefinition;

/// 場面の初期化、更新、演出と UI の共通入口。ワールドの更新と描画の順序は Game が決める。
class SceneBase
{
public:
    virtual ~SceneBase() = 0;
    SceneBase(const SceneBase&) = delete;
    SceneBase& operator=(const SceneBase&) = delete;

    virtual SceneName GetName() const = 0;
    virtual DayNightSettings GetDayNight() const { return {}; }
    virtual EnvironmentData GetEnvironment(float /*night*/) const { return {}; }
    float GetDaylight() const { return LightingBlender::GetDaylight(GetDayNight(), GetDirectionalLight().Direction); }
    DirectionalLightSettings GetRenderLight(float night, float surfaceSaturation) const
    {
        return m_Lighting.GetRenderLight(night, surfaceSaturation);
    }
    /// 足跡を描ける地形があるかを返す。false の場合は Game が足跡マップの更新と描画への適用を省く。
    virtual bool HasFootprintTerrain() const { return false; }
    virtual bool IsFootprintDrawingEnabled() const { return false; }
    /// 場面を初期化する。必要な配置や素材は派生クラスが用意する。既定の実装は何も作らず成功する。
    virtual bool Initialize(Game& game, std::string& error);
    virtual void Update(Game& game, float gameDeltaTime, float realDeltaTime);
    /// UI の演出はゲーム時間倍率の影響を受けない。
    virtual void UpdateUI(float realDeltaTime) { (void)realDeltaTime; }
    virtual bool IsGameplayActive() const { return true; }
    /// 世界（オブジェクト・弾・衝突）を進めるか。演出中は遊びを止めても世界は進める。
    virtual bool IsWorldRunning() const { return IsGameplayActive(); }
    /// 演出が決める世界の速さ（0 より大きく 1 以下）。オブジェクト・弾・粒子のゲーム時間に掛かり、演出とカメラは実時間のまま。
    virtual float GetWorldSpeed() const { return 1.0f; }
    /// false の間はポーズメニューを開かない。
    virtual bool CanPause() const { return true; }
    virtual void UpdatePresentation(Game& game, float realDeltaTime) { (void)game; (void)realDeltaTime; }
    /// Game が後処理後の UI 描画段階で呼ぶ。場面に必要な UI は派生クラスが描く。
    virtual void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) { (void)game; (void)renderer; (void)camera; (void)input; }
    /// Initialize の前に素材の事前読み込みが必要かを返す。
    virtual bool IsPreloadRequired() const { return false; }
    /// 素材を先に読み込む。世界のオブジェクトやカメラは Initialize で作る。
    virtual bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    /// 場面が使う関卡ファイル。空なら関卡を持たず、F1 の編集は使えない。
    virtual const std::string& GetSourcePath() const { static const std::string kNone; return kNone; }
#if defined(_DEBUG)
    /// 編集稿で使う天気の発射元を準備する。
    virtual bool PrepareWeatherChanges(const SceneDefinition& definition, std::string& error) { (void)definition; (void)error; return true; }
    /// 編集稿で同じ種類の場面を作り直す。nullptr なら Editor は GameScene で開く。
    virtual std::unique_ptr<SceneBase> CreateWithDefinition(const SceneDefinition& definition) const { (void)definition; return nullptr; }
    /// F1 の編集モードの切替。開くときはカメラを切り替える前、閉じるときは戻した後に Game が呼ぶ。
    virtual void OnEditorModeChanged(bool isEnabled) { (void)isEnabled; }
    /// F1 を閉じるまで演出の開始を保留しているか。
    virtual bool IsWaitingForEditorCamera() const { return false; }
    /// 編集中の演出を試しに再生する。始められなければ false。
    virtual bool CanPreviewCutscene() const { return true; }
    virtual std::string TakePreviewError() { return {}; }
    virtual bool PreviewCutscene(const CutsceneDefinition& definition) { (void)definition; return false; }
    /// 演出ファイルを保存した直後に呼ばれる。
    virtual void OnCutsceneSaved(const CutsceneDefinition& definition) { (void)definition; }
    /// 演出を改名した直後、編集稿を反映する前に呼ばれる。
    virtual void OnCutsceneRenamed(const std::string& id, const std::string& newId) { (void)id; (void)newId; }
    /// 場面が自分で持つ演出へ、エフェクトの改名を反映する。
    virtual void RenameEffects(const std::function<void(std::string& effectName)>& rename) { (void)rename; }
#endif
    /// 現在の平行光源。直接書き換えた値は光源の漸変中に上書きされる。
    DirectionalLightSettings& GetDirectionalLight() { return m_Lighting.GetCurrent().Directional; }
    /// 現在の平行光源。漸変中はその時点の値を返す。
    const DirectionalLightSettings& GetDirectionalLight() const { return m_Lighting.GetCurrent().Directional; }
    ToonSettings& GetToonSettings() { return m_Lighting.GetCurrent().Toon; }
    const ToonSettings& GetToonSettings() const { return m_Lighting.GetCurrent().Toon; }
    /// 光源・Toonを含む、現在の描画用設定。
    const AreaLightingSettings& GetLighting() const { return m_Lighting.GetCurrent(); }

protected:
    SceneBase() = default;
    // 現在の値から target へ seconds 秒で移る。0 以下は即時。
    void BlendLighting(const AreaLightingSettings& target, float seconds) { m_Lighting.BlendTo(target, seconds); }
    void UpdateLightingBlend(float deltaTime) { m_Lighting.Update(deltaTime); }

private:
    // 場面の設定は場面が持ち、Renderer は描画時の GPU データだけを持つ。
    LightingBlender m_Lighting;
};

inline SceneBase::~SceneBase() = default;
