#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Definition/ObjectOutlineSettings.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"
#include "Object/Character/Lucian/Animation/LucianAnimationTransitions.h"
#include "Tools/Editor/Character/LucianSettingsEditor.h"
#include "Tools/Editor/Scene/ScenePlacementTool.h"

class Game;
class GameScene;
class ShadowMapPass;
class PostProcessPipeline;

// 一つの一覧と Inspector が共用する選択対象。
struct EditorSelection
{
    // Stage から LightingProfile までは配置ファイルの内容。Rendering 以降は関卡をまたぐ共通設定。
    enum class Kind { Stage, Object, Area, CameraProfile, LightingProfile, Rendering, HitCameraShake, CameraOcclusion,
        EnemyMelee, EnemyRanged, EnemyAnimations, Bullets, HitStop, Particles, Footprints, LocalDisplay, Lock, Cutscene, Door };
    Kind Type = Kind::Stage;
    std::string Id;
};

// Debug 用。編集稿、選択、保存状態と世界への反映予約を管理する。
class SceneEditor final
{
public:
    SceneEditor();
    bool IsEnabled() const { return m_IsEnabled; }
    void SetEnabled(bool isEnabled);
    bool IsSimulationEnabled() const { return m_IsSimulationEnabled; }
    void SetSimulationEnabled(bool isEnabled) { m_IsSimulationEnabled = isEnabled; }
    // 停止中に世界を 1 フレームだけ進める要求。Game が次の更新で一度だけ受け取る。
    void RequestStep() { m_IsStepRequested = true; }
    bool ConsumeStepRequest() { return std::exchange(m_IsStepRequested, false); }
    // 上端の列で F1 を押したときの切替要求。Game が次の更新で F1 キーと同じ処理で受け取る。
    void RequestModeToggle() { m_IsModeToggleRequested = true; }
    bool ConsumeModeToggleRequest() { return std::exchange(m_IsModeToggleRequested, false); }
    ScenePlacementTool& GetPlacementTool() { return m_PlacementTool; }
    LucianSettingsEditor& GetCharacterSettingsEditor() { return m_CharacterSettingsEditor; }
    const SceneDefinition& GetDefinition() const { return m_Definition; }
    const std::string& GetSourcePath() const { return m_SourcePath; }
    bool HasDefinition() const { return m_HasDefinition; }
    // 配置ファイルの未保存状態。共通設定の変更は含めない。
    bool IsModified() const { return m_IsModified; }
    const EditorSelection& GetSelection() const { return m_Selection; }
    void Select(EditorSelection::Kind type, const std::string& id = {});
    const std::string& GetMessage() const { return m_Message; }
    void SetMessage(std::string message) { m_Message = std::move(message); }
    const std::string& GetStageFileMessage() const { return m_StageFileMessage; }
    void SetStageFileMessage(std::string message) { m_StageFileMessage = std::move(message); }
    // 次の更新で、配置ファイルだけを保存するよう予約する。
    void RequestSave(const std::string& path) { m_SavePath = path; m_IsSaveRequested = true; }
    void OnSceneLoadFailed(const std::string& error);
    // 編集稿の配置で場面を作り直す。敵など、生成時にだけ設定ファイルを読むものへ保存内容を反映する。
    void RequestStageRestart() { m_IsReloadPending = m_HasDefinition; }
    // Game のオブジェクト更新前に、予約された読み込み・反映・保存を処理する。
    void Update(Game& game);
    void NewStage();
    bool HasUntitledDraft() const { return !m_UntitledStageDrafts.empty(); }
    void RestoreUntitledDraft();
    bool Load(const std::string& path, std::string& error);
    bool Save(const std::string& path, std::string& error);
    bool SaveStage(const std::string& path, std::string& message);
    // 編集候補を検証し、受け付けた配置の即時反映を予約する。
    bool SetDefinition(const SceneDefinition& definition, bool isStageSettingsChanged, std::string& error);
    bool UpdateObject(const SceneObjectDefinition& object, std::string& error);
    bool UpdateArea(const StageAreaDefinition& area, std::string& error);
    bool AddObject(SceneObjectType type, std::string& error, int buildingIndex = 1);
    static SceneObjectDefinition CreateObjectDefinition(SceneObjectType type, int buildingIndex = 1);
    bool PlaceObject(const SceneObjectDefinition& definition, std::string& error);
    bool DuplicateObject(const std::string& id, std::string& error);
    bool RemoveObject(const std::string& id, std::string& error);
    void AddArea();
    bool DuplicateArea(const std::string& id, std::string& error);
    bool RemoveArea(const std::string& id, std::string& error);
    const LucianRenderingSettings& GetLucianSettings() const { return m_LucianSettings; }
    void SetLucianSettings(const LucianRenderingSettings& settings);
    // 共通設定は種類ごとに保存・再読込し、他の設定や配置には触れない。
    bool IsLucianModified() const { return m_IsLucianModified; }
    // 編集稿が設定ファイルか主役から読み込まれたか。未読込の中性値を編集・保存させないために使う。
    bool IsLucianLoaded() const { return m_IsLucianLoaded; }
    bool IsDroneProjectileCameraLoaded() const { return m_IsDroneProjectileCameraLoaded; }
    bool SaveLucianSettings(std::string& message);
    bool ReloadLucianSettings(std::string& error);
    const CameraInteractionSettings& GetDroneProjectileCameraSettings() const { return m_DroneProjectileCameraSettings; }
    void SetDroneProjectileCameraSettings(const CameraInteractionSettings& settings);
    bool IsDroneProjectileCameraModified() const { return m_IsDroneProjectileCameraModified; }
    bool SaveDroneProjectileCameraSettings(std::string& message);
    bool ReloadDroneProjectileCameraSettings(std::string& message);
    const LucianAnimationTransitions& GetAnimationSettings() const { return m_AnimationSettings; }
    void SetAnimationSettings(const LucianAnimationTransitions& settings);
    bool IsAnimationModified() const { return m_IsAnimationModified; }
    bool SaveAnimationSettings(std::string& error);
    bool ReloadAnimationSettings(std::string& error);
    void MarkRenderingModified() { m_IsRenderingModified = true; }
    bool IsRenderingModified() const { return m_IsRenderingModified; }
    bool SaveRenderingSettings(const ShadowMapPass& shadowPass, const PostProcessPipeline& postProcess,
        std::string& message);
    bool ReloadRenderingSettings(Game& game, std::string& message);
    // 種類ごとの外輪郭。rendering.json の outline に保存し、同じ種類のオブジェクトすべてへ反映する。
    const ObjectOutlineSettings& GetOutlineSettings() const { return m_OutlineSettings; }
    bool EnsureOutlineSettingsLoaded(std::string& message);
    void SetOutlineSettings(const ObjectOutlineSettings& settings);
    bool IsOutlineModified() const { return m_IsOutlineModified; }

private:
    void SwitchStageDraft(const GameScene& scene, const std::string& sceneKey, const std::string& draftKey, bool isSameStage);
    std::string MakeObjectId() const;
    std::string MakeAreaId() const;
    LucianSettingsEditor m_CharacterSettingsEditor;
    ScenePlacementTool m_PlacementTool;
    bool m_IsEnabled = false;
    bool m_IsSimulationEnabled = false;
    bool m_IsStepRequested = false;
    bool m_IsModeToggleRequested = false;
    SceneDefinition m_Definition;
    // 別の関卡を開始しても未保存の稿を元のファイルと組にして残す。
    std::map<std::string, SceneDefinition> m_StageDrafts;
    std::vector<SceneDefinition> m_UntitledStageDrafts;
    EditorSelection m_Selection;
    // 全 Lucian で共用する外観効果とアニメーション設定の編集稿。
    LucianRenderingSettings m_LucianSettings;
    CameraInteractionSettings m_DroneProjectileCameraSettings;
    LucianAnimationTransitions m_AnimationSettings;
    ObjectOutlineSettings m_OutlineSettings;
    std::string m_SourcePath;
    std::string m_SavePath;
    bool m_IsSaveRequested = false;
    std::string m_Message;
    std::string m_StageFileMessage;
    std::uint64_t m_SceneRevision = 0;
    bool m_HasDefinition = false;
    bool m_IsModified = false;
    // 次の更新で処理する配置・場面・共通設定の操作予約。
    bool m_IsApplyPending = false;
    bool m_IsStageSettingsPending = false;
    bool m_IsReloadPending = false;
    bool m_IsWaitingForReload = false;
    bool m_IsSharedLoaded = false;
    bool m_IsLucianLoaded = false;
    bool m_IsDroneProjectileCameraLoaded = false;
    bool m_IsSharedPending = false;
    bool m_IsDroneProjectileCameraPending = false;
    // 共通設定ごとの未保存状態。
    bool m_IsLucianModified = false;
    bool m_IsDroneProjectileCameraModified = false;
    bool m_IsAnimationModified = false;
    bool m_IsRenderingModified = false;
    bool m_IsOutlineLoaded = false;
    bool m_IsOutlineModified = false;
};
