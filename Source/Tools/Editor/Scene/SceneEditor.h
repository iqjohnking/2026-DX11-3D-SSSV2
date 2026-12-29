#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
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
class ShadowMapPass;
class PostProcessPipeline;

/// 一つの一覧と Inspector が共用する選択対象。
struct EditorSelection
{
    // 配置、区画、カメラや光源の設定、仕掛けと演出はステージの項目。共通設定の頁は ImGui_GameSettings が覚える。
    enum class Kind { Stage, Object, Area, CameraProfile, LightingProfile, EnvironmentProfile, Mechanism };
    Kind Type = Kind::Stage;
    std::string Id;
    std::optional<StageWeather> AreaWeather;
};

/// Debug 用。編集稿、選択、保存状態と世界への反映予約を管理する。
class SceneEditor final
{
public:
    SceneEditor();
    bool IsEnabled() const { return m_IsEnabled; }
    void SetEnabled(bool isEnabled);
    bool IsSimulationEnabled() const { return m_IsSimulationEnabled; }
    void SetSimulationEnabled(bool isEnabled) { m_IsSimulationEnabled = isEnabled; }
    /// 世界を 1 フレーム進めるよう要求する。Game は編集モードで世界が停止している場合に実行する。
    void RequestStep() { m_IsStepRequested = true; }
    bool ConsumeStepRequest() { return std::exchange(m_IsStepRequested, false); }
    /// 上端の列で F1 を押したときの切替要求。Game が次の更新で F1 キーと同じ処理で受け取る。
    void RequestModeToggle() { m_IsModeToggleRequested = true; }
    bool ConsumeModeToggleRequest() { return std::exchange(m_IsModeToggleRequested, false); }
    ScenePlacementTool& GetPlacementTool() { return m_PlacementTool; }
    LucianSettingsEditor& GetCharacterSettingsEditor() { return m_CharacterSettingsEditor; }
    bool IsStageChangePending() const { return m_IsApplyPending || m_IsReloadPending || m_IsWaitingForReload; }
    bool SaveCutscene(const CutsceneDefinition& draft, std::string& message);
    /// この演出を再生する規則。編集稿にない規則も、保存済みの配置に残っていれば返す。
    std::vector<std::string> FindCutsceneUsers(const std::string& id) const;
    /// 演出のファイルと、それを再生する規則を一緒に変える。未保存の配置には触れず、失敗したら全て元へ戻す。
    bool RenameCutscene(const std::string& id, const std::string& newId, std::string& message);
    /// 演出のファイルを消す。使われていないことは FindCutsceneUsers で先に確かめる。
    bool DeleteCutscene(const std::string& id, std::string& message);
    const SceneDefinition& GetDefinition() const { return m_Definition; }
    const std::string& GetSourcePath() const { return m_SourcePath; }
    bool HasDefinition() const { return m_HasDefinition; }
    /// 配置ファイルの未保存状態。共通設定の変更は含めない。
    bool IsModified() const { return m_IsModified; }
    const EditorSelection& GetSelection() const { return m_Selection; }
    const std::vector<std::string>& GetSelectedObjectIds() const { return m_SelectedObjectIds; }
    void SelectObjects(std::vector<std::string> ids, const std::string& activeId);
    bool ReparentSelection(const std::string& parentId, std::string& error);
    bool RequiresUniformScale() const;
    bool CanTiltSelection() const;
    bool TransformSelection(const DirectX::SimpleMath::Vector3& center, const DirectX::SimpleMath::Vector3& offset,
        const DirectX::SimpleMath::Vector3& rotation, float scale, std::string& error,
        const std::map<std::string, Transform>* initialTransforms = nullptr);
    bool RemoveObjects(const std::vector<std::string>& ids, std::string& error);
    void Select(EditorSelection::Kind type, const std::string& id = {}, std::optional<StageWeather> areaWeather = std::nullopt);
    const std::string& GetMessage() const { return m_Message; }
    void SetMessage(std::string message) { m_Message = std::move(message); }
    const std::string& GetStageFileMessage() const { return m_StageFileMessage; }
    void SetStageFileMessage(std::string message) { m_StageFileMessage = std::move(message); }
    /// 配置ファイルの保存を予約する。再読み込みを待っている場合は完了後に処理する。
    void RequestSave(const std::string& path) { m_SavePath = path; m_IsSaveRequested = true; }
    void OnSceneLoadFailed(const std::string& error);
    /// 編集稿の配置で場面を作り直す。敵など、生成時にだけ設定ファイルを読むものへ保存内容を反映する。
    void RequestStageRestart() { m_IsReloadPending = m_HasDefinition; }
    /// すべての配置の編集稿にある、particles.json のエフェクト名を渡す。書き換えても未保存の変更とは扱わない。
    void VisitEffectNames(const std::function<void(std::string& effectName)>& visit);
    /// Game のオブジェクト更新前に、予約された読み込み・反映・保存を処理する。
    void Update(Game& game);
    bool NewStage(std::string& error);
    enum class EnvironmentSection { Profile, DistanceFog, HeightFog, DustNoise };
    bool ResetEnvironment(EnvironmentSection section, std::string& error);
    bool HasUntitledDraft() const { return !m_UntitledStageDrafts.empty(); }
    void RestoreUntitledDraft();
    bool Load(const std::string& path, std::string& error);
    bool Save(const std::string& path, std::string& error);
    bool SaveStage(const std::string& path, std::string& message);
    /// 編集候補を読み込み時と同じ規則で検証し、受け付けた配置を次の編集更新で適用するよう予約する。
    bool SetDefinition(const SceneDefinition& definition, bool isStageSettingsChanged, std::string& error);
    bool UpdateObject(const SceneObjectDefinition& object, std::string& error);
    bool UpdateArea(const StageAreaDefinition& area, std::string& error);
    bool AddObject(SceneObjectType type, std::string& error, int buildingIndex = 1);
    static SceneObjectDefinition CreateObjectDefinition(SceneObjectType type, int buildingIndex = 1);
    bool PlaceObject(const SceneObjectDefinition& definition, std::string& error);
    bool DuplicateObjects(const std::vector<std::string>& ids, std::string& error);
    void RenameObject(const std::string& id, const std::string& name);
    void MoveObjects(const std::vector<std::string>& ids, std::uint64_t folder);
    void AddFolder(std::uint64_t parent, const std::string& name);
    void RenameFolder(std::uint64_t id, const std::string& name);
    void RemoveFolder(std::uint64_t id);
    bool HasSelectionChanged() const { return m_HasSelectionChanged; }
    void AcknowledgeSelection() { m_HasSelectionChanged = false; }
    bool DuplicateObject(const std::string& id, std::string& error);
    bool RemoveObject(const std::string& id, std::string& error);
    void AddArea(const std::optional<BoundingBoxAABB>& bounds = std::nullopt);
    bool DuplicateArea(const std::string& id, std::string& error);
    bool RemoveArea(const std::string& id, std::string& error);
    const LucianRenderingSettings& GetLucianSettings() const { return m_LucianSettings; }
    void SetLucianSettings(const LucianRenderingSettings& settings);
    /// Lucian の共通描画設定に未保存の変更があるかを返す。
    bool IsLucianModified() const { return m_IsLucianModified; }
    /// 編集稿が設定ファイルか主役から読み込まれたか。未読込の中性値を編集・保存させないために使う。
    bool IsLucianLoaded() const { return m_IsLucianLoaded; }
    bool IsDroneBulletCameraLoaded() const { return m_IsDroneBulletCameraLoaded; }
    bool SaveLucianSettings(std::string& message);
    bool ReloadLucianSettings(std::string& error);
    const CameraInteractionSettings& GetDroneBulletCameraSettings() const { return m_DroneBulletCameraSettings; }
    void SetDroneBulletCameraSettings(const CameraInteractionSettings& settings);
    bool IsDroneBulletCameraModified() const { return m_IsDroneBulletCameraModified; }
    bool SaveDroneBulletCameraSettings(std::string& message);
    bool ReloadDroneBulletCameraSettings(std::string& message);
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
    /// rendering.json の outline 区画で扱う、種類ごとの外輪郭設定を返す。
    const ObjectOutlineSettings& GetOutlineSettings() const { return m_OutlineSettings; }
    bool EnsureOutlineSettingsLoaded(std::string& message);
    void SetOutlineSettings(const ObjectOutlineSettings& settings);
    bool IsOutlineModified() const { return m_IsOutlineModified; }

private:
    void RestoreAppliedDefinition(const SceneDefinition& applied);
    void SwitchStageDraft(const SceneDefinition& sceneDefinition, const std::string& scenePath, const std::string& sceneKey,
        const std::string& draftKey, bool isSameStage);
    /// 物件を検証済みの形にそろえる。編集稿と同じものはそのまま使い、変わったものだけを JSON に変換して確かめる。
    std::vector<SceneObjectDefinition> CheckObjects(const std::vector<SceneObjectDefinition>& objects) const;
    /// 前に読んだ演出か、その検証に使った設定ファイルが変わっていたら、読み込み済みの演出を全て捨てる。
    void DiscardChangedCutscenes();
    /// 読み込み済みの演出を返す。まだなければファイルから読む。
    bool LoadCutscene(const SceneDefinition& stage, const std::string& id, CutsceneDefinition& outDefinition, std::string& error);
    std::string MakeAreaId() const;
    bool HasSelectedAncestor(const SceneObjectDefinition& object) const;
    LucianSettingsEditor m_CharacterSettingsEditor;
    ScenePlacementTool m_PlacementTool;
    bool m_IsEnabled = false;
    bool m_IsSimulationEnabled = false;
    bool m_IsStepRequested = false;
    bool m_IsModeToggleRequested = false;
    SceneDefinition m_Definition;
    // 数値をドラッグする間に演出を毎回読み直さないための、検証済みの演出。座標は変換前。鍵はファイルのパス。
    std::map<std::string, CutsceneDefinition> m_LoadedCutscenes;
    // 上の演出と、その検証に使った設定ファイルの更新時刻。
    std::map<std::filesystem::path, std::filesystem::file_time_type> m_CutsceneFileTimes;
    // 別の関卡を開始しても未保存の稿を元のファイルと組にして残す。
    std::map<std::string, SceneDefinition> m_StageDrafts;
    std::vector<SceneDefinition> m_UntitledStageDrafts;
    struct ObjectSelection
    {
        std::vector<std::string> Ids;
        std::string ActiveId;
    };
    std::optional<ObjectSelection> m_SelectionBeforeDuplicate;
    EditorSelection m_Selection;
    std::vector<std::string> m_SelectedObjectIds;
    bool m_HasSelectionChanged = false;
    // 全 Lucian で共用する外観効果とアニメーション設定の編集稿。
    LucianRenderingSettings m_LucianSettings;
    CameraInteractionSettings m_DroneBulletCameraSettings;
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
    std::optional<CutsceneDefinition> m_SavedCutscene;
    bool m_IsApplyPending = false;
    bool m_IsStageSettingsPending = false;
    bool m_IsReloadPending = false;
    bool m_IsWaitingForReload = false;
    bool m_IsSharedLoaded = false;
    bool m_IsLucianLoaded = false;
    bool m_IsDroneBulletCameraLoaded = false;
    bool m_IsSharedPending = false;
    bool m_IsDroneBulletCameraPending = false;
    // 共通設定ごとの未保存状態。
    bool m_IsLucianModified = false;
    bool m_IsDroneBulletCameraModified = false;
    bool m_IsAnimationModified = false;
    bool m_IsRenderingModified = false;
    bool m_IsOutlineLoaded = false;
    bool m_IsOutlineModified = false;
};
