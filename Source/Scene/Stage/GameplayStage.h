#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "Graphics/Particles/ParticleEmitter.h"
#include "Scene/Stage/Area/StageAreaController.h"
#include "Scene/Stage/Flow/StageCutscene.h"
#include "Scene/Stage/Flow/StageDoor.h"
#include "Scene/Stage/Flow/StageFlowController.h"

class Game;
class ObjectBase;
class PlayableCharacterBase;
class SceneDefinitionApplier;
class Texture;

// 遊び中のステージ。オブジェクトの所有と毎フレームの世界更新は Game に残す。
class GameplayStage final
{
public:
    GameplayStage() = default;
    GameplayStage(SceneDefinition definition, std::string sourcePath);
    // 再生中の演出を借用するため、ステージの複製と移動を禁止する。
    GameplayStage(const GameplayStage&) = delete;
    GameplayStage& operator=(const GameplayStage&) = delete;
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    // 光源・霧の目標と漸変秒数。現在値と漸変は Scene が持つ。光源と霧を変えるのは Area だけで、演出は触らない。
    struct LightingRequest
    {
        AreaLightingSettings Target;
        float BlendSeconds = 0.0f;
    };
    bool Initialize(Game& game, std::string& error);
    // deltaTime は実時間。扉の動きに使う。
    void Update(Game& game, float deltaTime);
    // 前回の受け取り以降に目標が変わっていれば返し、空にする。
    std::optional<LightingRequest> TakeLightingRequest() { return std::exchange(m_LightingRequest, std::nullopt); }
    void UpdatePresentation(float realDeltaTime);
    bool IsCutscenePlaying() const { return m_Cutscenes.IsPlaying(); }
    bool CanSkipCutscene() const { return m_Cutscenes.CanSkip(); }
    // 暗転の進み具合を演出へ渡す。remaining は 1 から 0。
    void SetCutsceneSkipFade(float remaining) { m_Cutscenes.SetSkipFade(remaining); }
    // 再生中の演出を最後まで進めた結果にし、完了として関卡の流れへ渡す。
    void SkipCutscene();
    bool IsGameplayActive() const { return m_FlowController.IsGameplayActive() && !m_Cutscenes.IsPlaying(); }
    const StageFlowController& GetFlowController() const { return m_FlowController; }
    std::shared_ptr<PlayableCharacterBase> GetPlayer() const;
    const StageAreaDefinition* GetCurrentArea() const;
    const SceneDefinition& GetDefinition() const;
    const std::string& GetSourcePath() const { return m_SourcePath; }

private:
    void UpdateGameplay(Game& game);
    // 適用できた Area の選択を返す。変化がなければ空。
    std::optional<StageAreaSelection> ApplyPlayerAreaSettings(Game& game);
    // 条件がそろったロックを開く。開いたロックを聞く扉は動き始め、演出は再生待ちに入る。
    void UpdateLocks();
    void Unlock(const std::string& lockId);
    // 演出が再生されていなければ、待っている演出を先頭から始める。
    void PlayPendingCutscene();
    void UpdateDoors(float deltaTime);
    // 関卡に wind があれば、玩家の足元へ追従する循環発射を始める。
    bool StartWind(std::string& error);
    // 配置したキャラクターの被弾を、ヒットストップとカメラの揺れへつなぐ。キャラクター側はどちらも参照しない。
    void BindHitFeedback();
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
    std::optional<LightingRequest> m_LightingRequest;
    StageFlowController m_FlowController;
    // 定義は Initialize 時の写し。Debug の即時編集は次の読み込みから反映される。
    struct LockState
    {
        StageLockDefinition Definition;
        bool IsUnlocked = false;
    };
    std::vector<LockState> m_Locks;
    std::vector<StageDoor> m_Doors;
    std::vector<std::unique_ptr<StageCutscene>> m_StageCutscenes;
    std::deque<StageCutscene*> m_PendingCutscenes;
    // 発射元だけが玩家に付いて動き、発射済みの沙は世界に残る。
    std::unique_ptr<ParticleEmitter> m_WindEmitter;
    bool m_IsParticleGroundQueryReady = false;
#if defined(_DEBUG)
    std::uint64_t m_AppliedSettingsRevision = 0;
    std::uint64_t m_AppliedObjectRevision = 0;
#endif
    // 再生中の演出を破棄時に終わらせるため、演出の持ち主より後に宣言する。
    CutsceneSystem m_Cutscenes;
};
