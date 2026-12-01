#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include "Graphics/Particles/ParticleEmitter.h"
#include "Scene/Stage/Area/StageAreaController.h"
#include "Scene/Stage/Flow/StageFlowController.h"

class Game;
class PlayableCharacterBase;
class SceneDefinitionApplier;
class Texture;

// 遊び中のステージ。オブジェクトの所有と毎フレームの世界更新は Game に残す。
class GameplayStage final
{
public:
    GameplayStage() = default;
    GameplayStage(SceneDefinition definition, std::string sourcePath);
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    // 成功時は光源を借用として返し、失敗時は nullptr。Scene は直後に描画用データへコピーする。
    const AreaLightingSettings* Initialize(Game& game, std::string& error);
    // 光源が変わった場合だけ、Initialize と同じ寿命の借用を返す。
    const AreaLightingSettings* Update(Game& game);
    bool UpdatePresentation(float realDeltaTime) { return m_FlowController.UpdatePresentation(realDeltaTime); }
    bool IsGameplayActive() const { return m_FlowController.IsGameplayActive(); }
    const StageFlowController& GetFlowController() const { return m_FlowController; }
    std::shared_ptr<PlayableCharacterBase> GetPlayer() const;
    const StageAreaDefinition* GetCurrentArea() const;
    const SceneDefinition& GetDefinition() const;
    const std::string& GetSourcePath() const { return m_SourcePath; }

private:
    const AreaLightingSettings* ApplyPlayerAreaSettings(Game& game);
    // 関卡に wind があれば、玩家の足元へ追従する循環発射を始める。
    bool StartWind(std::string& error);
    // 粒子の地面追従へ、今の地形の高度場を渡す。地形オブジェクトが世界に入った後に呼ぶ。
    void UpdateParticleGroundQuery(Game& game);
    SceneDefinition m_Definition;
    std::string m_SourcePath = "assets/stage/sandglass_route.json";
    bool m_IsFileLoadPending = true;
    // Game が持つ配置の対応表を借りる。ステージ自身は世界オブジェクトを所有しない。
    SceneDefinitionApplier* m_DefinitionApplier = nullptr;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    std::shared_ptr<const Texture> m_GroundIndicatorTexture;
    StageAreaController m_AreaController;
    StageFlowController m_FlowController;
    // 発射元だけが玩家に付いて動き、発射済みの沙は世界に残る。
    std::unique_ptr<ParticleEmitter> m_WindEmitter;
    bool m_IsParticleGroundQueryReady = false;
#if defined(_DEBUG)
    std::uint64_t m_AppliedSettingsRevision = 0;
    std::uint64_t m_AppliedObjectRevision = 0;
#endif
};
