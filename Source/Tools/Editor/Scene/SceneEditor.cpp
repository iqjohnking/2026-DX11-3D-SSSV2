#include "Tools/Editor/Scene/SceneEditor.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Core/Game.h"
#include "Cutscene/CutsceneLoader.h"
#include "File/AssetPath.h"

#include "Graphics/Settings/RenderingSettingsLoader.h"

#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettingsLoader.h"
#include "Object/Character/Lucian/LucianCharacter.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Definition/SceneDefinitionLoader.h"
#include "Scene/Definition/ObjectOutlineSettingsLoader.h"
#include "Scene/SceneManager.h"
#include "Scene/Scenes/GameScene.h"

#include "Tools/Editor/Scene/SceneDefinitionWriter.h"
#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Tools/Editor/SettingNameReferences.h"

namespace
{
    // 配置ファイルの規則が演出の ID を書く鍵。扉を指すときは数値なので、名前とは一致しない。
    constexpr std::array<std::string_view, 1> kCutsceneKeys = {"targetId"};

    // 演出の ID は、同じフォルダーの配置だけで通じる。
    std::string GetStageFolder(const std::string& stagePath)
    {
        return stagePath.substr(0, stagePath.find_last_of("/\\"));
    }

    // rendering.json の保存前後に、他の層が持つ outline・lucian 区画も確かめる。
    void ValidateOtherRenderingSections(const nlohmann::json& document)
    {
        ObjectOutlineSettingsLoader::Read(document);
        LucianRenderingSettingsLoader::Read(document);
    }

    std::string GetStageDraftKey(const std::string& path)
    {
        if (path.empty()) return {};
        std::string key, error;
        if (AssetPath::Resolve(path, key, error)) return key;
        return path;
    }

    // ファイルがなければ最小の時刻を返し、作成と削除も変化として扱えるようにする。
    std::filesystem::file_time_type GetWriteTime(const std::filesystem::path& path)
    {
        std::error_code error;
        const auto time = std::filesystem::last_write_time(path, error);
        return error ? std::filesystem::file_time_type::min() : time;
    }

    CameraInteractionSettings GetNewObjectCameraInteraction(SceneObjectType type)
    {
#pragma warning(push)
#pragma warning(error: 4062)
        switch (type)
        {
        case SceneObjectType::StageGround:
        case SceneObjectType::StageDoor:
        case SceneObjectType::StagePlatform:
        case SceneObjectType::StageRamp:
        case SceneObjectType::StageCylinder:
        case SceneObjectType::StageBuilding:
            return {.IsCollisionEnabled = true, .IsNearFadeEnabled = true};
        case SceneObjectType::EnemyRobot:
        case SceneObjectType::EnemyRobotRanged:
        case SceneObjectType::EnemyRobotFlying:
        case SceneObjectType::EnemyRobotBoss:
        case SceneObjectType::Goal:
        case SceneObjectType::Checkpoint:
            return {.IsNearFadeEnabled = true};
        case SceneObjectType::Lucian:
            return {.IsNearFadeEnabled = true, .IsFarFadeEnabled = true};
        }
#pragma warning(pop)
        return {};
    }
}

// ===== 準備 =====

SceneEditor::SceneEditor() = default;

// 退避した稿かファイルを読み込み、その配置で場面を再構築する。
bool SceneEditor::Load(const std::string& path, std::string& error)
{
    auto parked = m_StageDrafts.extract(GetStageDraftKey(path));
    const bool hasParkedDraft = !parked.empty();
    SceneDefinition next;
    if (!hasParkedDraft)
    {
        if (!SceneDefinitionLoader::Load(path, next, error)) return false;
    }
    else
    {
        next = std::move(parked.mapped());
    }

    m_Definition = std::move(next);
    m_SourcePath = path;
    m_IsSaveRequested = false;
    m_HasDefinition = m_IsReloadPending = true;
    m_IsModified = hasParkedDraft;
    Select(EditorSelection::Kind::Stage);
    return true;
}

SceneObjectDefinition SceneEditor::CreateObjectDefinition(SceneObjectType type, int buildingIndex)
{
    SceneObjectDefinition object;
    object.Type = type;
    if (type == SceneObjectType::StageBuilding)
    {
        object.BuildingIndex = buildingIndex;
        // 建物モデルは原寸だと主役に対して大きすぎるため、半分の大きさで置く。
        object.InitialTransform.SetScale({0.5f, 0.5f, 0.5f});
    }
    if (type == SceneObjectType::StageDoor)
    {
        object.Door = StageDoorDefinition{.OpenSeconds = 1.0f, .DropDistance = object.Size.y};
    }
    object.CameraInteraction = GetNewObjectCameraInteraction(type);
    return object;
}

void SceneEditor::SetEnabled(bool isEnabled)
{
    m_IsEnabled = isEnabled;
    m_PlacementTool.SelectMoveTool();
    m_IsSimulationEnabled = false;
    m_IsStepRequested = false;
    m_PlacementTool.Reset();
}

// JSON 変換と読み込み側の検証を通した編集候補を受け付ける。
bool SceneEditor::SetDefinition(const SceneDefinition& definition, bool isStageSettingsChanged, std::string& error)
{
    try
    {
        SceneDefinition checked;
        DiscardChangedCutscenes();
        const std::vector<SceneObjectDefinition> objects = CheckObjects(definition.Objects);
        const auto loadCutscene = [this](const SceneDefinition& stage, const std::string& id, CutsceneDefinition& outDefinition, std::string& loadError)
        {
            return LoadCutscene(stage, id, outDefinition, loadError);
        };
        const nlohmann::json document = SceneDefinitionWriter::EncodeWithoutObjects(definition);
        if (!SceneDefinitionLoader::DecodeEdited(document, objects, loadCutscene, definition.StagePath, checked, error)) return false;

        m_Definition = std::move(checked);
        m_IsModified = m_IsApplyPending = true;
        m_IsStageSettingsPending |= isStageSettingsChanged;
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

std::vector<SceneObjectDefinition> SceneEditor::CheckObjects(const std::vector<SceneObjectDefinition>& objects) const
{
    std::vector<SceneObjectDefinition> result;
    result.reserve(objects.size());
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        const SceneObjectDefinition& object = objects[index];
        // 追加や削除がなければ同じ位置にある。ずれているときだけ ID で探す。
        const bool isSamePlace = index < m_Definition.Objects.size() && m_Definition.Objects[index].Id == object.Id;
        const SceneObjectDefinition* current = isSamePlace ? &m_Definition.Objects[index] : m_Definition.FindObject(object.Id);
        if (current && *current == object)
        {
            result.push_back(object);
        }
        else
        {
            result.push_back(SceneDefinitionLoader::DecodeObject(SceneDefinitionWriter::EncodeObject(object)));
        }
    }
    return result;
}

void SceneEditor::DiscardChangedCutscenes()
{
    const bool isChanged = std::ranges::any_of(m_CutsceneFileTimes, [](const auto& file) { return GetWriteTime(file.first) != file.second; });
    if (!isChanged) return;

    m_LoadedCutscenes.clear();
    m_CutsceneFileTimes.clear();
}

bool SceneEditor::LoadCutscene(const SceneDefinition& stage, const std::string& id, CutsceneDefinition& outDefinition, std::string& error)
{
    const std::string path = CutsceneLoader::Path(stage, id);
    auto found = m_LoadedCutscenes.find(path);
    if (found == m_LoadedCutscenes.end())
    {
        // 読む前の時刻を残し、読んでいる間の変更にも次の編集で気付けるようにする。
        std::vector<std::string> files = CutsceneLoader::ListCheckedSettings();
        files.push_back(path);
        for (const std::string& file : files)
        {
            const std::filesystem::path resolved = AssetPath::ResolveFilePath(file);
            m_CutsceneFileTimes.try_emplace(resolved, GetWriteTime(resolved));
        }
        CutsceneDefinition loaded;
        if (!CutsceneLoader::Load(stage, id, loaded, error)) return false;
        found = m_LoadedCutscenes.emplace(path, std::move(loaded)).first;
    }
    outDefinition = found->second;
    return true;
}

bool SceneEditor::SaveCutscene(const CutsceneDefinition& draft, std::string& message)
{
    const auto& stage = m_Definition;
    CutsceneDefinition checked = draft;
    const bool isVictory = CutsceneLoader::IsVictory(stage, draft);
    if (!CutsceneLoader::ValidateDraft(checked, stage, message) || !CutsceneLoader::Prepare(checked, stage, isVictory, message)) return false;
    // 配置より先に新しい ID を保存すると、元のステージを開けなくなる。
    if (m_IsModified)
    {
        SceneDefinition saved;
        CutsceneDefinition onDisk = draft;
        if (!SceneDefinitionLoader::Load(stage.StagePath, saved, message) ||
            !CutsceneLoader::Prepare(onDisk, saved, CutsceneLoader::IsVictory(saved, draft), message))
        {
            message = "Save the stage first. " + message;
            return false;
        }
    }
    if (!CutsceneLoader::Save(stage, draft, message)) return false;
    m_Definition.PreparedCutscenes.insert_or_assign(draft.Id, checked);
    m_SavedCutscene = std::move(checked);
    return true;
}

std::vector<std::string> SceneEditor::FindCutsceneUsers(const std::string& id) const
{
    std::vector<std::string> users;
    for (const StageMechanismDefinition& rule : m_Definition.Mechanisms)
    {
        if (rule.IsCutsceneAction() && rule.TargetId == id)
        {
            users.push_back("Rule " + rule.Id);
        }
    }
    if (!users.empty()) return users;

    // 編集稿で規則を外しても、保存するまでは配置ファイルが演出を指している。
    const std::string folder = GetStageFolder(m_Definition.StagePath);
    for (const std::string& reference : SettingNameReferences::FindFileReferences({.Keys = kCutsceneKeys, .Folder = folder}, id))
    {
        const bool isUnreadable = reference.ends_with(SettingNameReferences::kUnreadableNote);
        users.push_back(isUnreadable ? reference : reference + " (save the stage first)");
    }
    return users;
}

bool SceneEditor::RenameCutscene(const std::string& id, const std::string& newId, std::string& message)
{
    const std::string newPath = CutsceneLoader::Path(m_Definition, newId);
    const std::filesystem::path oldFile = AssetPath::ResolveFilePath(CutsceneLoader::Path(m_Definition, id));
    const std::filesystem::path newFile = AssetPath::ResolveFilePath(newPath);
    std::error_code fileError;
    // rename は既存のファイルを置き換えるため、先に確かめる。
    if (std::filesystem::exists(newFile, fileError) || fileError)
    {
        message = newPath + " already exists.";
        return false;
    }
    std::filesystem::rename(oldFile, newFile, fileError);
    if (fileError)
    {
        message = "Could not rename the file to " + newPath + ".";
        return false;
    }

    const std::string folder = GetStageFolder(m_Definition.StagePath);
    const SettingNameReferences::Format references = {.Keys = kCutsceneKeys, .Folder = folder};
    std::vector<std::string> changedFiles;
    if (SettingNameReferences::RenameInFiles(references, {{id, newId}}, changedFiles, message))
    {
        SceneDefinition next = m_Definition;
        for (StageMechanismDefinition& rule : next.Mechanisms)
        {
            if (rule.IsCutsceneAction() && rule.TargetId == id)
            {
                rule.TargetId = newId;
            }
        }
        // 保存済みの配置と編集稿の両方が、新しい名前で読めるときだけ確定する。
        SceneDefinition saved;
        const bool wasModified = m_IsModified;
        if (SceneDefinitionLoader::Load(m_Definition.StagePath, saved, message) && SetDefinition(next, true, message))
        {
            // 規則の名前はファイルにも書いたので、未保存の変更は増えていない。
            m_IsModified = wasModified;
            message = "Renamed to " + newPath + ".";
            for (const std::string& file : changedFiles)
            {
                message += " Updated " + file + ".";
            }
            return true;
        }
        std::string restoreError;
        if (!SettingNameReferences::RenameInFiles(references, {{newId, id}}, changedFiles, restoreError))
        {
            message += " " + restoreError;
        }
    }
    std::filesystem::rename(newFile, oldFile, fileError);
    if (fileError)
    {
        message += " Could not restore the file name from " + newPath + ".";
    }
    return false;
}

bool SceneEditor::DeleteCutscene(const std::string& id, std::string& message)
{
    const std::string path = CutsceneLoader::Path(m_Definition, id);
    std::error_code error;
    if (!std::filesystem::remove(AssetPath::ResolveFilePath(path), error))
    {
        message = "Could not delete " + path + ".";
        return false;
    }
    m_Definition.PreparedCutscenes.erase(id);
    message = "Deleted " + path + ".";
    return true;
}

void SceneEditor::VisitEffectNames(const std::function<void(std::string& effectName)>& visit)
{
    m_Definition.VisitEffectNames(visit);
    for (auto& [path, draft] : m_StageDrafts)
    {
        draft.VisitEffectNames(visit);
    }
    for (SceneDefinition& draft : m_UntitledStageDrafts)
    {
        draft.VisitEffectNames(visit);
    }
    if (m_SavedCutscene)
    {
        m_SavedCutscene->VisitEffectNames(visit);
    }
}

void SceneEditor::SetLucianSettings(const LucianRenderingSettings& settings)
{
    m_LucianSettings = settings;
    m_IsLucianModified = m_IsSharedPending = true;
}

void SceneEditor::SetDroneBulletCameraSettings(const CameraInteractionSettings& settings)
{
    m_DroneBulletCameraSettings = settings;
    m_IsDroneBulletCameraModified = true;
    m_IsDroneBulletCameraPending = m_IsSharedPending = true;
}

void SceneEditor::SetAnimationSettings(const LucianAnimationTransitions& settings)
{
    m_AnimationSettings = settings;
    m_IsAnimationModified = m_IsSharedPending = true;
}

void SceneEditor::SetOutlineSettings(const ObjectOutlineSettings& settings)
{
    m_OutlineSettings = settings;
    m_IsOutlineModified = m_IsSharedPending = true;
}

// ===== 毎フレーム =====

void SceneEditor::Update(Game& game)
{
    bool isApplied = true;
    SceneManager& scenes = *SceneManager::GetInstance();
    // 関卡ファイルを持つ場面だけを編集する。
    SceneBase* scene = scenes.GetCurrentScene();
    if (scene && scene->GetSourcePath().empty())
    {
        scene = nullptr;
    }
    // 保存済みの演出は物件の編集と分けて反映し、配置の差し戻しに巻き込まない。
    if (m_SavedCutscene)
    {
        if (scene && scenes.GetSceneRevision() == m_SceneRevision && scene->GetSourcePath() == m_SourcePath)
        {
            game.GetSceneDefinitionApplier().UpdateCutscene(*m_SavedCutscene);
        }
        m_SavedCutscene.reset();
    }
    // ----- 場面が変わったときの同期 -----
    // 場面切り替え後の配置と、保持している編集稿・共通設定を同期する。
    if (scene && scenes.GetSceneRevision() != m_SceneRevision)
    {
        m_SceneRevision = scenes.GetSceneRevision();
        const std::string& scenePath = scene->GetSourcePath();
        const std::string sceneKey = GetStageDraftKey(scenePath);
        const std::string draftKey = GetStageDraftKey(m_SourcePath);
        const bool isSameStage = sceneKey == draftKey;
        if (!m_IsReloadPending && (!m_IsWaitingForReload || !isSameStage))
        {
            SwitchStageDraft(game.GetSceneDefinitionApplier().GetAppliedDefinition(), scenePath, sceneKey, draftKey, isSameStage);
        }
        m_IsWaitingForReload = false;
        const std::shared_ptr<LucianCharacter> player = std::dynamic_pointer_cast<LucianCharacter>(game.GetSceneDefinitionApplier().GetPlayer());
        if (!m_IsSharedLoaded && player)
        {
            // 主役がいない間に設定ファイルから読んだ編集稿は、主役の値で上書きしない。
            if (!m_IsLucianLoaded)
            {
                m_LucianSettings = player->GetRenderingSettings();
                m_IsLucianLoaded = true;
            }
            m_AnimationSettings = player->GetAnimationController().GetTransitions();
            if (!m_IsOutlineLoaded)
            {
                m_OutlineSettings = game.GetSceneDefinitionApplier().GetOutlineSettings();
                m_IsOutlineLoaded = true;
            }
            m_IsSharedLoaded = true;
        }
        m_IsSharedPending = true;
    }
    // ----- 再読み込みと、その完了待ち -----
    if (m_IsReloadPending)
    {
        // 開いている関卡の再読み込みなら同じ種類の場面で、別の関卡なら GameScene で開く。
        std::unique_ptr<SceneBase> next;
        if (scene && GetStageDraftKey(scene->GetSourcePath()) == GetStageDraftKey(m_SourcePath))
        {
            next = scene->CreateWithDefinition(m_Definition);
        }
        if (!next)
        {
            next = std::make_unique<GameScene>(m_Definition, m_SourcePath);
        }
        scenes.ChangeScene(std::move(next));
        m_IsReloadPending = false;
        m_SelectionBeforeDuplicate.reset();
        m_IsApplyPending = m_IsStageSettingsPending = false;
        m_IsWaitingForReload = true;
        return;
    }
    if (!scene || m_IsWaitingForReload)
    {
        if (m_IsSaveRequested && !m_IsWaitingForReload)
        {
            m_IsSaveRequested = false;
            SaveStage(m_SavePath, m_StageFileMessage);
        }
        return;
    }
    // ----- 編集内容の反映 -----
    if (m_IsApplyPending)
    {
        const bool isWeatherReady = !m_IsStageSettingsPending || scene->PrepareWeatherChanges(m_Definition, m_Message);
        if (!isWeatherReady || !game.GetSceneDefinitionApplier().ApplyChanges(game, m_Definition, m_IsStageSettingsPending, m_Message))
        {
            // 反映できなかった候補は保存対象にしない。前の有効な配置へ戻す。
            RestoreAppliedDefinition(game.GetSceneDefinitionApplier().GetAppliedDefinition());
            isApplied = false;
        }
        m_SelectionBeforeDuplicate.reset();
        m_IsApplyPending = m_IsStageSettingsPending = false;
    }
    if (m_IsSharedPending)
    {
        if (const std::shared_ptr<LucianCharacter> player = std::dynamic_pointer_cast<LucianCharacter>(game.GetSceneDefinitionApplier().GetPlayer()))
        {
            player->ApplyRenderingSettings(m_LucianSettings);
            player->GetAnimationController().SetTransitions(m_AnimationSettings);
            // 場面が変わっても、未保存の子弾設定は編集稿を使う。
            if (m_IsDroneBulletCameraPending || m_IsDroneBulletCameraModified)
            {
                player->SetDroneBulletCameraInteraction(m_DroneBulletCameraSettings);
            }
            else
            {
                m_DroneBulletCameraSettings = player->GetDroneBulletCameraInteraction();
                m_IsDroneBulletCameraLoaded = true;
            }
            m_IsDroneBulletCameraPending = false;
        }
        // 編集稿を読み込む前の中性値で、生成済みの外輪郭を消さない。
        if (m_IsOutlineLoaded)
        {
            game.GetSceneDefinitionApplier().SetOutlineSettings(m_OutlineSettings);
        }
        m_IsSharedPending = false;
    }
    m_CharacterSettingsEditor.Update();
    // ----- 保存 -----
    if (m_IsSaveRequested)
    {
        m_IsSaveRequested = false;
        if (isApplied)
        {
            SaveStage(m_SavePath, m_StageFileMessage);
        }
        else
        {
            m_StageFileMessage = "Stage was not saved because the changes could not be applied. " + m_Message;
        }
    }
}

bool SceneEditor::UpdateObject(const SceneObjectDefinition& object, std::string& error)
{
    SceneDefinition next = m_Definition;
    SceneObjectDefinition* found = next.FindObject(object.Id);
    if (!found)
    {
        error = "Object was not found.";
        return false;
    }
    *found = object;
    return SetDefinition(next, false, error);
}

bool SceneEditor::UpdateArea(const StageAreaDefinition& area, std::string& error)
{
    SceneDefinition next = m_Definition;
    StageAreaDefinition* found = next.FindArea(area.Id);
    if (!found)
    {
        error = "Area was not found.";
        return false;
    }
    *found = area;
    return SetDefinition(next, true, error);
}

// ===== 細部 =====

// ----- 場面と選択 -----

void SceneEditor::RestoreAppliedDefinition(const SceneDefinition& applied)
{
    m_Definition = applied;
    if (!m_SelectionBeforeDuplicate) return;

    ObjectSelection previous = std::move(*m_SelectionBeforeDuplicate);
    m_SelectionBeforeDuplicate.reset();
    m_PlacementTool.Reset();
    // 同じフレームで追加した物件は、差し戻した配置に存在しない場合がある。
    std::erase_if(previous.Ids, [this](const std::string& id) { return !m_Definition.FindObject(id); });
    if (!previous.Ids.empty() && !m_Definition.FindObject(previous.ActiveId))
    {
        previous.ActiveId = previous.Ids.front();
    }
    SelectObjects(std::move(previous.Ids), previous.ActiveId);
}

// 開いた場面に合わせて編集稿を切り替える。別の関卡へ移るときは未保存の稿を退避し、その場面の退避稿があれば戻す。
void SceneEditor::SwitchStageDraft(const SceneDefinition& sceneDefinition, const std::string& scenePath, const std::string& sceneKey,
    const std::string& draftKey, bool isSameStage)
{
    if (m_HasDefinition && m_IsModified && isSameStage)
    {
        m_IsApplyPending = m_IsStageSettingsPending = true;
    }
    else
    {
        if (m_HasDefinition && !isSameStage)
        {
            m_StageFileMessage.clear();
            m_IsSaveRequested = false;
            if (m_IsModified)
            {
                if (m_SourcePath.empty())
                {
                    m_UntitledStageDrafts.push_back(std::move(m_Definition));
                    m_StageFileMessage = "Unsaved new stage kept. Use Restore unsaved new stage to resume editing.";
                }
                else
                {
                    m_StageDrafts.insert_or_assign(draftKey, std::move(m_Definition));
                    m_StageFileMessage = "Unsaved stage draft kept. Open its file again to resume editing.";
                }
            }
        }
        auto parked = m_StageDrafts.extract(sceneKey);
        m_IsModified = !parked.empty();
        if (m_IsModified)
        {
            m_Definition = std::move(parked.mapped());
            m_StageFileMessage = "Restored the unsaved stage draft.";
        }
        else
        {
            m_Definition = sceneDefinition;
        }
        m_SourcePath = scenePath;
        m_HasDefinition = true;
        m_IsApplyPending = m_IsStageSettingsPending = m_IsModified;
        Select(EditorSelection::Kind::Stage);
    }
}

void SceneEditor::Select(EditorSelection::Kind type, const std::string& id, std::optional<StageWeather> areaWeather)
{
    if (type == EditorSelection::Kind::Stage)
    {
        m_PlacementTool.Reset();
    }
    if (type == EditorSelection::Kind::Area || type == EditorSelection::Kind::Object)
    {
        m_PlacementTool.SetAreaSelectionEnabled(type == EditorSelection::Kind::Area);
    }
    m_SelectionBeforeDuplicate.reset();
    m_Selection = {type, id, areaWeather};
    m_SelectedObjectIds.clear();
    if (type == EditorSelection::Kind::Object)
    {
        m_SelectedObjectIds.push_back(m_Selection.Id);
    }
    m_HasSelectionChanged = true;
}

void SceneEditor::SelectObjects(std::vector<std::string> ids, const std::string& activeId)
{
    if (ids.empty())
    {
        Select(EditorSelection::Kind::Stage);
        return;
    }
    Select(EditorSelection::Kind::Object, activeId);
    m_SelectedObjectIds = std::move(ids);
}

void SceneEditor::OnSceneLoadFailed(const std::string& error)
{
    m_IsWaitingForReload = false;
    m_StageFileMessage = "Stage initialization failed; the editable configuration is preserved. " + error;
}

// 地面とプレイヤーを配置した新しい編集稿を作り、場面の再構築を予約する。
bool SceneEditor::NewStage(std::string& error)
{
    SceneDefinition next;
    next.Name = "New Stage";
    next.PlayerId = "2";
    next.NextObjectId = 3;
    next.CameraProfiles = m_Definition.CameraProfiles;
    next.LightingProfiles = m_Definition.LightingProfiles;
    next.DayNight = m_Definition.DayNight;
    next.EnvironmentProfiles = m_Definition.EnvironmentProfiles;
    next.DefaultEnvironmentProfileId = m_Definition.DefaultEnvironmentProfileId;
    next.EnvironmentBlendSeconds = m_Definition.EnvironmentBlendSeconds;
    next.SkyboxTexture = m_Definition.SkyboxTexture;
    next.DefaultCameraProfileId = m_Definition.DefaultCameraProfileId;
    next.DefaultLightingProfileId = m_Definition.DefaultLightingProfileId;
    if (next.CameraProfiles.empty())
    {
        next.CameraProfiles.emplace(next.DefaultCameraProfileId, AreaCameraSettings{});
    }
    // 編集元がない場合はメインステージの保存値から昼夜の設定を引き継ぐ。
    if (next.LightingProfiles.empty() || next.EnvironmentProfiles.empty())
    {
        SceneDefinition defaults;
        std::string path;
        if (!SceneDefinitionLoader::LoadMainStage(path, defaults, error)) return false;

        if (next.LightingProfiles.empty())
        {
            next.LightingProfiles.emplace(next.DefaultLightingProfileId, defaults.LightingProfiles.at(defaults.DefaultLightingProfileId));
            next.DayNight = defaults.DayNight;
        }
        if (next.EnvironmentProfiles.empty())
        {
            next.EnvironmentProfiles.emplace(next.DefaultEnvironmentProfileId, defaults.EnvironmentProfiles.at(defaults.DefaultEnvironmentProfileId));
            next.SkyboxTexture = defaults.SkyboxTexture;
        }
    }
    SceneObjectDefinition ground;
    ground.Id = "1";
    ground.Name = "Ground";
    ground.CameraInteraction = GetNewObjectCameraInteraction(ground.Type);
    ground.Size = {32.0f, 1.0f, 28.0f};
    next.Objects.push_back(ground);
    SceneObjectDefinition player;
    player.Id = next.PlayerId;
    player.Name = "Lucian";
    player.Type = SceneObjectType::Lucian;
    player.CameraInteraction = GetNewObjectCameraInteraction(player.Type);
    player.InitialTransform.SetPosition({0.0f, 0.0f, -3.0f});
    next.Objects.push_back(player);
    // 新規ステージにも保存前から登場演出を用意する。
    SceneDefinition checked;
    if (!SceneDefinitionLoader::Decode(nlohmann::json(SceneDefinitionWriter::Encode(next)), {}, checked, error)) return false;
    m_Definition = std::move(checked);
    m_HasDefinition = m_IsModified = m_IsReloadPending = true;
    m_SourcePath.clear();
    m_IsSaveRequested = false;
    Select(EditorSelection::Kind::Stage);
    return true;
}

// 他の未保存の編集は残し、選択中の環境だけをファイルから戻す。
bool SceneEditor::ResetEnvironment(EnvironmentSection section, std::string& error)
{
    error.clear();
    if (m_SourcePath.empty())
    {
        error = "Save the stage before resetting environment settings.";
        return false;
    }
    const std::string& id = m_Selection.Id;
    if (m_Selection.Type != EditorSelection::Kind::EnvironmentProfile || !m_Definition.EnvironmentProfiles.contains(id))
    {
        error = "Select an existing environment profile.";
        return false;
    }
    SceneDefinition saved;
    if (!SceneDefinitionLoader::Load(m_SourcePath, saved, error)) return false;
    const auto found = saved.EnvironmentProfiles.find(id);
    if (found == saved.EnvironmentProfiles.end())
    {
        error = "No saved environment profile with ID '" + id + "'.";
        return false;
    }

    const AreaEnvironmentSettings& source = found->second;
    SceneDefinition next = m_Definition;
    AreaEnvironmentSettings& profile = next.EnvironmentProfiles.at(id);
    switch (section)
    {
    case EnvironmentSection::Profile:
        profile = source;
        break;
    case EnvironmentSection::DistanceFog:
        profile.IsDistanceFogEnabled = source.IsDistanceFogEnabled;
        profile.Fog.Distance = source.Fog.Distance;
        profile.NightFog = source.NightFog;
        break;
    case EnvironmentSection::HeightFog:
        profile.IsHeightFogEnabled = source.IsHeightFogEnabled;
        profile.Fog.HeightFog = source.Fog.HeightFog;
        profile.NightHeightFog = source.NightHeightFog;
        break;
    case EnvironmentSection::DustNoise:
        profile.IsDustNoiseEnabled = source.IsDustNoiseEnabled;
        profile.Fog.DustNoise = source.Fog.DustNoise;
        profile.NightDust = source.NightDust;
        break;
    }
    if (profile == m_Definition.EnvironmentProfiles.at(id)) return true;
    return SetDefinition(next, true, error);
}

void SceneEditor::RestoreUntitledDraft()
{
    if (!HasUntitledDraft()) return;

    m_Definition = std::move(m_UntitledStageDrafts.back());
    m_UntitledStageDrafts.pop_back();
    m_SourcePath.clear();
    m_IsSaveRequested = false;
    m_HasDefinition = m_IsModified = m_IsReloadPending = true;
    Select(EditorSelection::Kind::Stage);
}

// ----- 関卡の保存 -----

// 編集稿を配置ファイルへ保存し、保存先と変更状態を更新する。
bool SceneEditor::Save(const std::string& path, std::string& error)
{
    if (!m_HasDefinition)
    {
        error = "No stage configuration to save.";
        return false;
    }
    if (!SceneDefinitionWriter::Save(path, m_Definition, error)) return false;

    if (path != m_SourcePath)
    {
        m_Definition.StagePath = path;
        m_IsReloadPending = true;
    }
    m_SourcePath = path;
    m_StageDrafts.erase(GetStageDraftKey(path));
    m_IsModified = false;
    return true;
}

// 配置ファイルだけを保存する。共通設定はそれぞれの保存操作で保存する。
bool SceneEditor::SaveStage(const std::string& path, std::string& message)
{
    // 保存元は編集稿。遊びで変化したオブジェクトの状態は収集しない。
    if (m_IsReloadPending || m_IsWaitingForReload)
    {
        message = "Stage is loading. Save again after loading finishes.";
        return false;
    }
    if (!Save(path, message)) return false;

    message = "Saved stage: " + path;
    return true;
}

// ----- 物体と区域の編集 -----

namespace
{
    void AssignObjectIdentity(SceneDefinition& stage, SceneObjectDefinition& object)
    {
        object.Id = std::to_string(stage.NextObjectId++);
        const std::string base = object.Name.empty() ? ImGui_SceneEditor::ObjectTypeName(object.Type) : object.Name;
        object.Name = base;
        int suffix = 1;
        while (std::ranges::any_of(stage.Objects, [&](const SceneObjectDefinition& other) { return other.Name == object.Name; }))
        {
            object.Name = base + " (" + std::to_string(suffix++) + ")";
        }
    }
}

// 表示の整理では物体を作り直さず、親子関係も変えない。
// 反映済みの配置にも写す。写さないと、保存した後に場面を作り直したとき、整理する前の配置で編集稿が上書きされる。
void SceneEditor::RenameObject(const std::string& id, const std::string& name)
{
    if (SceneObjectDefinition* object = m_Definition.FindObject(id))
    {
        object->Name = name.empty() ? ImGui_SceneEditor::ObjectTypeName(object->Type) : name;
        m_IsModified = m_IsApplyPending = true;
    }
}

void SceneEditor::MoveObjects(const std::vector<std::string>& ids, std::uint64_t folder)
{
    if (folder && !m_Definition.Folders.contains(folder)) return;
    for (const std::string& id : ids)
    {
        if (SceneObjectDefinition* object = m_Definition.FindObject(id))
        {
            object->FolderId = folder;
            m_IsModified = m_IsApplyPending = true;
        }
    }
}

void SceneEditor::AddFolder(std::uint64_t parent, const std::string& name)
{
    if (name.empty() || (parent && !m_Definition.Folders.contains(parent)) || m_Definition.NextFolderId == UINT64_MAX) return;
    m_Definition.Folders.emplace(m_Definition.NextFolderId++, SceneDefinition::Folder{name, parent});
    m_IsModified = m_IsApplyPending = true;
}

void SceneEditor::RenameFolder(std::uint64_t id, const std::string& name)
{
    if (name.empty() || !m_Definition.Folders.contains(id)) return;
    m_Definition.Folders.at(id).Name = name;
    m_IsModified = m_IsApplyPending = true;
}

void SceneEditor::RemoveFolder(std::uint64_t id)
{
    if (!m_Definition.Folders.contains(id)) return;
    const auto parent = m_Definition.Folders.at(id).ParentId;
    for (auto& entry : m_Definition.Folders)
    {
        if (entry.second.ParentId == id)
        {
            entry.second.ParentId = parent;
        }
    }
    for (SceneObjectDefinition& object : m_Definition.Objects)
    {
        if (object.FolderId == id)
        {
            object.FolderId = parent;
        }
    }
    m_Definition.Folders.erase(id);
    m_IsModified = m_IsApplyPending = true;
}

std::string SceneEditor::MakeAreaId() const
{
    for (std::size_t index = 1;; ++index)
    {
        const std::string id = "area_" + std::to_string(index);
        if (!m_Definition.FindArea(id)) return id;
    }
}

bool SceneEditor::AddObject(SceneObjectType type, std::string& error, int buildingIndex)
{
    if (!m_HasDefinition || type == SceneObjectType::Lucian || type < SceneObjectType::StageGround || type > SceneObjectType::EnemyRobotBoss)
    {
        error = "Choose terrain, an enemy or a goal; the stage keeps one player.";
        return false;
    }
    SceneDefinition next = m_Definition;
    SceneObjectDefinition object = CreateObjectDefinition(type, buildingIndex);
    AssignObjectIdentity(next, object);
    const SceneObjectDefinition* selected =
        (m_Selection.Type == EditorSelection::Kind::Object) ? next.FindObject(m_Selection.Id) : nullptr;
    if (selected)
    {
        object.InitialTransform.SetPosition(next.GetObjectWorldTransform(*selected).GetPosition() + DirectX::SimpleMath::Vector3(2.0f, 0.0f, 0.0f));
    }
    next.Objects.push_back(object);
    if (!SetDefinition(next, false, error)) return false;

    Select(EditorSelection::Kind::Object, object.Id);
    return true;
}

// 新規配置も既存の検証と次フレームの反映を通す。
bool SceneEditor::PlaceObject(const SceneObjectDefinition& definition, std::string& error)
{
    if (!m_HasDefinition || definition.Type == SceneObjectType::Lucian)
    {
        error = "Choose terrain, an enemy or a goal; the stage keeps one player.";
        return false;
    }
    SceneDefinition next = m_Definition;
    SceneObjectDefinition object = definition;
    AssignObjectIdentity(next, object);
    next.Objects.push_back(object);
    if (!SetDefinition(next, false, error)) return false;

    Select(EditorSelection::Kind::Object, object.Id);
    return true;
}

bool SceneEditor::DuplicateObject(const std::string& id, std::string& error)
{
    return DuplicateObjects({id}, error);
}

bool SceneEditor::DuplicateObjects(const std::vector<std::string>& ids, std::string& error)
{
    if (ids.empty()) return false;
    SceneDefinition next = m_Definition;
    std::map<std::string, std::string> copies;
    for (const std::string& id : ids)
    {
        const SceneObjectDefinition* found = m_Definition.FindObject(id);
        if (!found || id == m_Definition.PlayerId)
        {
            error = "Cannot duplicate the player or a missing object.";
            return false;
        }
        SceneObjectDefinition copy = *found;
        AssignObjectIdentity(next, copy);
        copies.emplace(id, copy.Id);
        next.Objects.push_back(copy);
    }
    for (const auto& [originalId, copyId] : copies)
    {
        SceneObjectDefinition* copy = next.FindObject(copyId);
        if (!copy) return false;
        const auto parent = copies.find(copy->ParentId);
        if (parent != copies.end())
        {
            copy->ParentId = parent->second;
        }
        else
        {
            const auto position = m_Definition.GetObjectWorldTransform(*copy).GetPosition();
            next.SetObjectWorldPosition(*copy, position + DirectX::SimpleMath::Vector3(2.0f, 0.0f, 0.0f));
        }
    }
    if (!SetDefinition(next, false, error)) return false;
    std::vector<std::string> duplicates;
    for (const std::string& id : ids)
    {
        duplicates.push_back(copies.at(id));
    }
    // 反映前に続けて複製した場合も、最初の選択に戻せるようにする。
    ObjectSelection previous = m_SelectionBeforeDuplicate ?
        std::move(*m_SelectionBeforeDuplicate) : ObjectSelection{m_SelectedObjectIds, m_Selection.Id};
    SelectObjects(std::move(duplicates), copies.at(ids.front()));
    m_SelectionBeforeDuplicate = std::move(previous);
    return true;
}

bool SceneEditor::HasSelectedAncestor(const SceneObjectDefinition& object) const
{
    const SceneObjectDefinition* current = &object;
    while (!current->ParentId.empty())
    {
        if (std::ranges::find(m_SelectedObjectIds, current->ParentId) != m_SelectedObjectIds.end()) return true;
        current = m_Definition.FindObject(current->ParentId);
        if (!current) return false;
    }
    return false;
}

bool SceneEditor::ReparentSelection(const std::string& parentId, std::string& error)
{
    if (m_SelectedObjectIds.empty()) return false;
    const SceneObjectDefinition* parent = m_Definition.FindObject(parentId);
    if (!parentId.empty())
    {
        if (!parent || !Transform::CanParent(parent->InitialTransform.GetScale()))
        {
            error = "A parent must have positive, uniform scale.";
            return false;
        }
        if (std::ranges::find(m_SelectedObjectIds, parentId) != m_SelectedObjectIds.end() || HasSelectedAncestor(*parent))
        {
            error = "Cannot parent an object to itself or one of its descendants.";
            return false;
        }
    }
    SceneDefinition next = m_Definition;
    for (const std::string& id : m_SelectedObjectIds)
    {
        SceneObjectDefinition* object = next.FindObject(id);
        if (!object)
        {
            error = "Object was not found: " + id;
            return false;
        }
        // 親子をまとめて移すときは、選択内の階層を維持する。
        if (HasSelectedAncestor(*object) || object->ParentId == parentId) continue;
        const Transform world = m_Definition.GetObjectWorldTransform(*object);
        object->ParentId = parentId;
        object->InitialTransform = parent ? Transform::RelativeTo(world, m_Definition.GetObjectWorldTransform(*parent)) : world;
    }
    if (!SetDefinition(next, false, error)) return false;
    m_HasSelectionChanged = true;
    return true;
}

bool SceneEditor::RequiresUniformScale() const
{
    if (m_SelectedObjectIds.empty()) return false;
    if (m_SelectedObjectIds.size() > 1) return true;
    return std::ranges::any_of(m_Definition.Objects, [this](const SceneObjectDefinition& child)
    {
        return child.ParentId == m_SelectedObjectIds.front();
    });
}

bool SceneEditor::CanTiltSelection() const
{
    // 選択していない子も親と一緒に回転する。
    for (const SceneObjectDefinition& object : m_Definition.Objects)
    {
        if (AllowsFullRotation(object.Type, !object.Heightmap.empty())) continue;
        if (std::ranges::find(m_SelectedObjectIds, object.Id) != m_SelectedObjectIds.end()) return false;
        if (HasSelectedAncestor(object)) return false;
    }
    return true;
}

bool SceneEditor::TransformSelection(const DirectX::SimpleMath::Vector3& center, const DirectX::SimpleMath::Vector3& offset,
    const DirectX::SimpleMath::Vector3& rotation, float scale, std::string& error,
    const std::map<std::string, Transform>* initialTransforms)
{
    using DirectX::SimpleMath::Vector3;
    if (m_SelectedObjectIds.empty() || !(scale > 0.0f))
    {
        error = "Select objects and use a positive scale.";
        return false;
    }

    Transform change;
    change.SetRotation(rotation);
    change.SetScale({scale, scale, scale});
    SceneDefinition next = m_Definition;
    for (const std::string& id : m_SelectedObjectIds)
    {
        SceneObjectDefinition* object = next.FindObject(id);
        if (!object)
        {
            error = "Object was not found: " + id;
            return false;
        }
        // 選択した祖先から変換が伝わる子は二重に動かさない。
        if (HasSelectedAncestor(*object)) continue;

        if (initialTransforms)
        {
            const auto initial = initialTransforms->find(id);
            if (initial == initialTransforms->end())
            {
                error = "Selection changed during scaling.";
                return false;
            }
            object->InitialTransform = initial->second;
            if (scale == 1.0f && rotation == Vector3::Zero && offset == Vector3::Zero) continue;
        }
        const Transform world = m_Definition.GetObjectWorldTransform(*object);
        Vector3 position = world.GetPosition() + offset;
        if (rotation != Vector3::Zero || scale != 1.0f)
        {
            const Vector3 relative = world.GetPosition() - center;
            position = center + offset + Vector3::TransformNormal(relative, change.GetMatrix());
        }
        m_Definition.SetObjectWorldPosition(*object, position);
        if (scale != 1.0f)
        {
            object->InitialTransform.SetScale(object->InitialTransform.GetScale() * scale);
        }
        if (rotation != Vector3::Zero)
        {
            Transform rotated = Transform::Compose(world, change);
            if (const SceneObjectDefinition* parent = m_Definition.FindObject(object->ParentId))
            {
                rotated = Transform::RelativeTo(rotated, m_Definition.GetObjectWorldTransform(*parent));
            }
            object->InitialTransform.SetRotation(rotated.GetRotation());
        }
    }
    return SetDefinition(next, false, error);
}

bool SceneEditor::RemoveObject(const std::string& id, std::string& error)
{
    return RemoveObjects({id}, error);
}

bool SceneEditor::RemoveObjects(const std::vector<std::string>& ids, std::string& error)
{
    if (ids.empty()) return false;
    if (std::ranges::find(ids, m_Definition.PlayerId) != ids.end())
    {
        error = "The stage requires its player.";
        return false;
    }
    SceneDefinition next = m_Definition;
    for (const std::string& id : ids)
    {
        if (!next.RemoveObject(id))
        {
            error = "Object was not found: " + id;
            return false;
        }
    }
    for (SceneObjectDefinition& child : next.Objects)
    {
        if (std::ranges::find(ids, child.ParentId) != ids.end())
        {
            child.InitialTransform = m_Definition.GetObjectWorldTransform(child);
            child.ParentId.clear();
        }
    }
    if (!SetDefinition(next, false, error)) return false;

    Select(EditorSelection::Kind::Stage);
    return true;
}

void SceneEditor::AddArea(const std::optional<BoundingBoxAABB>& bounds)
{
    if (!m_HasDefinition) return;

    SceneDefinition next = m_Definition;
    StageAreaDefinition area;
    area.Id = MakeAreaId();
    area.Bounds.Min = {-2.0f, -2.0f, -2.0f};
    area.Bounds.Max = {2.0f, 4.0f, 2.0f};
    if (bounds)
    {
        area.Bounds = *bounds;
    }
    m_Message.clear();
    next.StageAreas.push_back(area);
    if (SetDefinition(next, true, m_Message))
    {
        Select(EditorSelection::Kind::Area, area.Id);
    }
}

bool SceneEditor::DuplicateArea(const std::string& id, std::string& error)
{
    const StageAreaDefinition* found = m_Definition.FindArea(id);
    if (!found)
    {
        error = "Area was not found.";
        return false;
    }
    SceneDefinition next = m_Definition;
    StageAreaDefinition copy = *found;
    copy.Id = MakeAreaId();
    next.StageAreas.push_back(copy);
    if (!SetDefinition(next, true, error)) return false;

    Select(EditorSelection::Kind::Area, copy.Id);
    return true;
}

bool SceneEditor::RemoveArea(const std::string& id, std::string& error)
{
    SceneDefinition next = m_Definition;
    if (!next.RemoveArea(id))
    {
        error = "Area was not found.";
        return false;
    }
    if (!SetDefinition(next, true, error)) return false;

    Select(EditorSelection::Kind::Stage);
    return true;
}

// ----- 設定ファイルの保存と再読込 -----

bool SceneEditor::SaveLucianSettings(std::string& message)
{
    const auto writeLucian = [this](nlohmann::ordered_json& document) { LucianRenderingSettingsLoader::Write(document, m_LucianSettings); };
    if (!RenderingSettingsLoader::SaveSections(ValidateOtherRenderingSections, writeLucian, message)) return false;

    message = std::string("Saved Lucian effects: ") + RenderingSettingsLoader::kPath;

    m_IsLucianModified = false;
    return true;
}

bool SceneEditor::ReloadLucianSettings(std::string& error)
{
    LucianRenderingSettings settings;
    if (!LucianRenderingSettingsLoader::Load(settings, error)) return false;

    m_LucianSettings = settings;
    m_IsSharedPending = true;
    m_IsLucianModified = false;
    m_IsLucianLoaded = true;
    return true;
}

bool SceneEditor::SaveDroneBulletCameraSettings(std::string& message)
{
    if (!LucianDataLoader::SaveDroneBulletCameraInteraction(m_DroneBulletCameraSettings, message)) return false;

    m_IsDroneBulletCameraModified = false;
    message = "Saved drone bullet camera settings.";
    return true;
}

bool SceneEditor::ReloadDroneBulletCameraSettings(std::string& message)
{
    LucianCharacterData data;
    if (!LucianDataLoader::LoadCharacter(data, message)) return false;

    m_DroneBulletCameraSettings = data.Drone.Shooting.CameraInteraction;
    m_IsDroneBulletCameraModified = false;
    m_IsDroneBulletCameraLoaded = true;
    m_IsDroneBulletCameraPending = m_IsSharedPending = true;
    message = "Reloaded drone bullet camera settings.";
    return true;
}

bool SceneEditor::SaveAnimationSettings(std::string& error)
{
    if (!m_AnimationSettings.Save(LucianAnimationTransitions::kDefaultPath, error)) return false;

    m_IsAnimationModified = false;
    return true;
}

// 保存済みの内容へ戻す。読み込みに失敗した場合は編集稿を保持する。
bool SceneEditor::ReloadAnimationSettings(std::string& error)
{
    LucianAnimationTransitions settings;
    if (!settings.Load(LucianAnimationTransitions::kDefaultPath, error)) return false;

    m_AnimationSettings = settings;
    m_IsAnimationModified = false;
    m_IsSharedPending = true;
    return true;
}

// 陰影・後処理と外輪郭を一度に保存する。
bool SceneEditor::SaveRenderingSettings(const ShadowMapPass& shadowPass, const PostProcessPipeline& postProcess,
    std::string& message)
{
    if (!EnsureOutlineSettingsLoaded(message) ||
        !RenderingSettingsLoader::Save(shadowPass, postProcess, ValidateOtherRenderingSections,
            [this](nlohmann::ordered_json& document) { ObjectOutlineSettingsLoader::Write(document, m_OutlineSettings); }, message)) return false;

    m_IsRenderingModified = m_IsOutlineModified = false;
    return true;
}

bool SceneEditor::ReloadRenderingSettings(Game& game, std::string& message)
{
    if (!game.ReloadRenderingSettings(message, &m_OutlineSettings)) return false;

    m_IsOutlineLoaded = m_IsSharedPending = true;
    m_IsRenderingModified = m_IsOutlineModified = false;
    return true;
}

bool SceneEditor::EnsureOutlineSettingsLoaded(std::string& message)
{
    if (m_IsOutlineLoaded) return true;
    m_IsOutlineLoaded = ObjectOutlineSettingsLoader::Load(m_OutlineSettings, message);
    return m_IsOutlineLoaded;
}
