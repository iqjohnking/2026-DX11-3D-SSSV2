#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include "SceneDefinition.h"
#include "RenderingSettings.h"
#include "LucianAnimationTransitions.h"

class Game;

// 一つの一覧と Inspector が共用する選択対象。
struct EditorSelection
{
    enum class Kind { Stage, Object, Area, CameraProfile, LightingProfile, Rendering };
    Kind Type = Kind::Stage;
    std::string Id;
};

// Debug 用。編集稿、選択、保存状態と世界への反映予約を管理する。
class SceneEditor final
{
public:
    const SceneDefinition& GetDefinition() const { return m_Definition; }
    const std::string& GetSourcePath() const { return m_SourcePath; }
    bool HasDefinition() const { return m_HasDefinition; }
    bool IsModified() const { return m_Modified; }
    bool HasUnsavedChanges() const;
    const EditorSelection& GetSelection() const { return m_Selection; }
    void Select(EditorSelection::Kind type, const std::string& id = {});
    const std::string& GetMessage() const { return m_Message; }
    void SetMessage(std::string message) { m_Message = std::move(message); }
    // 次の更新で、配置と変更済みの共通設定を保存するよう予約する。
    void RequestSave(const std::string& path) { m_SavePath = path; m_SaveRequested = true; }
    void OnSceneLoadFailed(const std::string& error);
    // Game の物件更新前に、予約された読み込み・反映・保存を処理する。
    void Update(Game& game);
    void NewStage();
    bool Load(const std::string& path, std::string& error);
    bool Save(const std::string& path, std::string& error);
    bool SaveAll(Game& game, const std::string& path, std::string& error);
    // 編集候補を検証し、受け付けた配置の即時反映を予約する。
    bool SetDefinition(const SceneDefinition& definition, bool stageSettingsChanged, std::string& error);
    bool UpdateObject(const SceneObjectDefinition& object, std::string& error);
    bool UpdateArea(const StageAreaDefinition& area, std::string& error);
    bool AddObject(SceneObjectType type, std::string& error);
    bool DuplicateObject(const std::string& id, std::string& error);
    bool RemoveObject(const std::string& id, std::string& error);
    void AddArea();
    bool DuplicateArea(const std::string& id, std::string& error);
    bool RemoveArea(const std::string& id, std::string& error);
    const LucianRenderingSettings& GetLucianSettings() const { return m_LucianSettings; }
    void SetLucianSettings(const LucianRenderingSettings& settings);
    bool ReloadLucianSettings(std::string& error);
    const LucianAnimationTransitions& GetAnimationSettings() const { return m_AnimationSettings; }
    void SetAnimationSettings(const LucianAnimationTransitions& settings);
    void MarkRenderingModified() { m_RenderingModified = true; }

private:
    std::string MakeObjectId() const;
    std::string MakeAreaId() const;
    SceneDefinition m_Definition;
    EditorSelection m_Selection;
    // 全 Lucian で共用する外観効果とアニメーション設定の編集稿。
    LucianRenderingSettings m_LucianSettings = RenderingSettings::DefaultLucianSettings();
    LucianAnimationTransitions m_AnimationSettings;
    std::string m_SourcePath;
    std::string m_SavePath;
    bool m_SaveRequested = false;
    std::string m_Message;
    std::uint64_t m_SceneRevision = 0;
    bool m_HasDefinition = false;
    bool m_Modified = false;
    // 次の更新で処理する配置・場面・共通設定の操作予約。
    bool m_PendingApply = false;
    bool m_PendingStageSettings = false;
    bool m_PendingReload = false;
    bool m_WaitingForReload = false;
    bool m_SharedLoaded = false;
    bool m_PendingShared = false;
    // 一括保存の対象となる共通設定の変更状態。
    bool m_LucianModified = false;
    bool m_AnimationModified = false;
    bool m_RenderingModified = false;
};
