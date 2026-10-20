#include "SceneEditor.h"

#include <algorithm>
#include <exception>
#include "Game.h"
#include "GameScene.h"
#include "SceneManager.h"
#include "SceneDefinitionLoader.h"
#include "SceneDefinitionWriter.h"
#include "LucianCharacter.h"
#include "SceneDefinitionApplier.h"

SceneEditor::SceneEditor() = default;

bool SceneEditor::HasUnsavedChanges() const
{
    return m_Modified || m_LucianModified || m_AnimationModified || m_RenderingModified;
}

void SceneEditor::Select(EditorSelection::Kind type, const std::string& id)
{
    m_Selection = {type, id};
}

void SceneEditor::OnSceneLoadFailed(const std::string& error)
{
    m_WaitingForReload = false;
    m_Message = "Stage initialization failed; the editable configuration is preserved. " + error;
}

void SceneEditor::Update(Game& game)
{
    bool applied = true;
    SceneManager& scenes = *SceneManager::GetInstance();
    auto* scene = dynamic_cast<GameScene*>(scenes.GetCurrentScene());
    // 場面切り替え後の配置と、保持している編集稿・共通設定を同期する。
    if (scene && scenes.GetSceneRevision() != m_SceneRevision)
    {
        m_SceneRevision = scenes.GetSceneRevision();
        if (!m_HasDefinition || (!m_Modified && !m_WaitingForReload))
        {
            m_Definition = scene->GetDefinition();
            m_SourcePath = scene->GetSourcePath();
            m_HasDefinition = true;
            Select(EditorSelection::Kind::Stage);
        }
        else if (!m_WaitingForReload) m_PendingApply = m_PendingStageSettings = true;
        m_WaitingForReload = false;
        const auto player = std::dynamic_pointer_cast<LucianCharacter>(game.GetSceneDefinitionApplier().GetPlayer());
        if (!m_SharedLoaded && player)
        {
            m_LucianSettings = {player->IsFaceSDFEnabled(), player->GetAlphaDitherParams()};
            m_AnimationSettings = player->GetAnimationController().GetTransitionOverrides();
            m_SharedLoaded = true;
        }
        m_PendingShared = true;
    }
    if (m_PendingReload)
    {
        scenes.ChangeScene(std::make_unique<GameScene>(m_Definition, m_SourcePath));
        m_PendingReload = false;
        m_PendingApply = m_PendingStageSettings = false;
        m_WaitingForReload = true;
        return;
    }
    if (!scene || m_WaitingForReload)
    {
        if (m_SaveRequested && !m_WaitingForReload)
        {
            m_SaveRequested = false;
            SaveAll(game, m_SavePath, m_Message);
        }
        return;
    }
    if (m_PendingApply)
    {
        if (!game.GetSceneDefinitionApplier().ApplyChanges(game, m_Definition, m_PendingStageSettings, m_Message))
        {
            // 反映できなかった候補は保存対象にしない。前の有効な配置へ戻す。
            m_Definition = game.GetSceneDefinitionApplier().GetAppliedDefinition();
            applied = false;
        }
        m_PendingApply = m_PendingStageSettings = false;
    }
    if (m_PendingShared)
    {
        if (const auto player = std::dynamic_pointer_cast<LucianCharacter>(game.GetSceneDefinitionApplier().GetPlayer()))
        {
            RenderingSettings::ApplyLucianSettings(m_LucianSettings, *player);
            player->GetAnimationController().SetTransitionOverrides(m_AnimationSettings);
        }
        m_PendingShared = false;
    }
    if (m_SaveRequested)
    {
        m_SaveRequested = false;
        if (applied) SaveAll(game, m_SavePath, m_Message);
    }
}

// 地面とプレイヤーを配置した新しい編集稿を作り、場面の再構築を予約する。
void SceneEditor::NewStage()
{
    SceneDefinition next;
    next.Name = "New Stage";
    next.PlayerId = "player";
    next.CameraProfiles = m_Definition.CameraProfiles;
    next.LightingProfiles = m_Definition.LightingProfiles;
    next.DefaultCameraProfileId = m_Definition.DefaultCameraProfileId;
    next.DefaultLightingProfileId = m_Definition.DefaultLightingProfileId;
    if (next.CameraProfiles.empty()) next.CameraProfiles.emplace(next.DefaultCameraProfileId, AreaCameraSettings{});
    if (next.LightingProfiles.empty()) next.LightingProfiles.emplace(next.DefaultLightingProfileId, AreaLightingSettings{});
    SceneObjectDefinition ground;
    ground.Id = "ground";
    ground.Size = {32.0f, 1.0f, 28.0f};
    next.Objects.push_back(ground);
    SceneObjectDefinition player;
    player.Id = next.PlayerId;
    player.Type = SceneObjectType::Lucian;
    player.InitialTransform.SetPosition({0.0f, 0.0f, -3.0f});
    next.Objects.push_back(player);
    m_Definition = std::move(next);
    m_HasDefinition = m_Modified = m_PendingReload = true;
    m_SourcePath.clear();
    Select(EditorSelection::Kind::Stage);
}

// JSON ファイルを編集稿へ読み込み、指定配置で場面を再構築するよう予約する。
bool SceneEditor::Load(const std::string& path, std::string& error)
{
    SceneDefinition next;
    if (!SceneDefinitionLoader::Load(path, next, error)) return false;
    m_Definition = std::move(next);
    m_SourcePath = path;
    m_HasDefinition = m_PendingReload = true;
    m_Modified = false;
    Select(EditorSelection::Kind::Stage);
    return true;
}

// 編集稿を配置ファイルへ保存し、保存先と変更状態を更新する。
bool SceneEditor::Save(const std::string& path, std::string& error)
{
    if (!m_HasDefinition) { error = "No stage configuration to save."; return false; }
    if (!SceneDefinitionWriter::Save(path, m_Definition, error)) return false;
    m_SourcePath = path;
    m_Modified = false;
    return true;
}

bool SceneEditor::SaveAll(Game& game, const std::string& path, std::string& error)
{
    // 保存元は編集稿。遊びで変化した物件の状態は収集しない。
    if (m_PendingReload || m_WaitingForReload) { error = "Stage is loading. Save again after loading finishes."; return false; }
    if (!Save(path, error)) return false;
    if (m_LucianModified)
    {
        if (!RenderingSettings::SaveLucianSettings(m_LucianSettings, error)) return false;
        m_LucianModified = false;
    }
    if (m_AnimationModified)
    {
        if (!m_AnimationSettings.Save(LucianAnimationTransitions::kDefaultPath, error)) return false;
        m_AnimationModified = false;
    }
    if (m_RenderingModified)
    {
        if (!RenderingSettings::Save(game.GetShadowMapPass(), error)) return false;
        m_RenderingModified = false;
    }
    error = "Saved stage and modified shared settings.";
    return true;
}

// JSON 変換と読み込み側の検証を通した編集候補を受け付ける。
bool SceneEditor::SetDefinition(const SceneDefinition& definition, bool stageSettingsChanged, std::string& error)
{
    try
    {
        SceneDefinition checked;
        if (!SceneDefinitionLoader::Decode(SceneDefinitionWriter::Encode(definition), checked, error)) return false;
        m_Definition = std::move(checked);
        m_Modified = m_PendingApply = true;
        m_PendingStageSettings |= stageSettingsChanged;
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool SceneEditor::UpdateObject(const SceneObjectDefinition& object, std::string& error)
{
    SceneDefinition next = m_Definition;
    const auto found = std::find_if(next.Objects.begin(), next.Objects.end(),
        [&object](const SceneObjectDefinition& value) { return value.Id == object.Id; });
    if (found == next.Objects.end()) { error = "Object was not found."; return false; }
    *found = object;
    return SetDefinition(next, false, error);
}

bool SceneEditor::UpdateArea(const StageAreaDefinition& area, std::string& error)
{
    SceneDefinition next = m_Definition;
    const auto found = std::find_if(next.StageAreas.begin(), next.StageAreas.end(),
        [&area](const StageAreaDefinition& value) { return value.Id == area.Id; });
    if (found == next.StageAreas.end()) { error = "Area was not found."; return false; }
    *found = area;
    return SetDefinition(next, true, error);
}

std::string SceneEditor::MakeObjectId() const
{
    for (std::size_t index = 1;; ++index)
    {
        const std::string id = "object_" + std::to_string(index);
        if (std::none_of(m_Definition.Objects.begin(), m_Definition.Objects.end(),
            [&id](const SceneObjectDefinition& object) { return object.Id == id; })) return id;
    }
}

std::string SceneEditor::MakeAreaId() const
{
    for (std::size_t index = 1;; ++index)
    {
        const std::string id = "area_" + std::to_string(index);
        if (std::none_of(m_Definition.StageAreas.begin(), m_Definition.StageAreas.end(),
            [&id](const StageAreaDefinition& area) { return area.Id == id; })) return id;
    }
}

bool SceneEditor::AddObject(SceneObjectType type, std::string& error)
{
    if (!m_HasDefinition || type == SceneObjectType::Lucian || type < SceneObjectType::StageGround || type > SceneObjectType::EnemyRobot)
    { error = "Choose terrain or an enemy; the stage keeps one player."; return false; }
    SceneDefinition next = m_Definition;
    SceneObjectDefinition object;
    object.Id = MakeObjectId();
    object.Type = type;
    const auto selected = std::find_if(next.Objects.begin(), next.Objects.end(),
        [this](const SceneObjectDefinition& value) { return value.Id == m_Selection.Id && m_Selection.Type == EditorSelection::Kind::Object; });
    if (selected != next.Objects.end()) object.InitialTransform.SetPosition(selected->InitialTransform.GetPosition() + DirectX::SimpleMath::Vector3(2.0f, 0.0f, 0.0f));
    next.Objects.push_back(object);
    if (!SetDefinition(next, false, error)) return false;
    Select(EditorSelection::Kind::Object, object.Id);
    return true;
}

bool SceneEditor::DuplicateObject(const std::string& id, std::string& error)
{
    const auto found = std::find_if(m_Definition.Objects.begin(), m_Definition.Objects.end(),
        [&id](const SceneObjectDefinition& object) { return object.Id == id; });
    if (found == m_Definition.Objects.end() || id == m_Definition.PlayerId) { error = "Only terrain and enemies can be duplicated."; return false; }
    SceneDefinition next = m_Definition;
    SceneObjectDefinition copy = *found;
    copy.Id = MakeObjectId();
    copy.InitialTransform.SetPosition(copy.InitialTransform.GetPosition() + DirectX::SimpleMath::Vector3(2.0f, 0.0f, 0.0f));
    next.Objects.push_back(copy);
    if (!SetDefinition(next, false, error)) return false;
    Select(EditorSelection::Kind::Object, copy.Id);
    return true;
}

bool SceneEditor::RemoveObject(const std::string& id, std::string& error)
{
    if (id == m_Definition.PlayerId) { error = "The stage requires its player."; return false; }
    SceneDefinition next = m_Definition;
    if (!std::erase_if(next.Objects, [&id](const SceneObjectDefinition& value) { return value.Id == id; })) { error = "Object was not found."; return false; }
    if (!SetDefinition(next, false, error)) return false;
    Select(EditorSelection::Kind::Stage);
    return true;
}

void SceneEditor::AddArea()
{
    if (!m_HasDefinition) return;
    SceneDefinition next = m_Definition;
    StageAreaDefinition area;
    area.Id = MakeAreaId();
    area.Bounds.Min = {-2.0f, -2.0f, -2.0f};
    area.Bounds.Max = {2.0f, 4.0f, 2.0f};
    next.StageAreas.push_back(area);
    if (SetDefinition(next, true, m_Message)) Select(EditorSelection::Kind::Area, area.Id);
}

bool SceneEditor::DuplicateArea(const std::string& id, std::string& error)
{
    const auto found = std::find_if(m_Definition.StageAreas.begin(), m_Definition.StageAreas.end(),
        [&id](const StageAreaDefinition& value) { return value.Id == id; });
    if (found == m_Definition.StageAreas.end()) { error = "Area was not found."; return false; }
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
    if (!std::erase_if(next.StageAreas, [&id](const StageAreaDefinition& value) { return value.Id == id; })) { error = "Area was not found."; return false; }
    if (!SetDefinition(next, true, error)) return false;
    Select(EditorSelection::Kind::Stage);
    return true;
}

void SceneEditor::SetLucianSettings(const LucianRenderingSettings& settings)
{
    m_LucianSettings = settings;
    m_LucianModified = m_PendingShared = true;
}

void SceneEditor::SetAnimationSettings(const LucianAnimationTransitions& settings)
{
    m_AnimationSettings = settings;
    m_AnimationModified = m_PendingShared = true;
}

bool SceneEditor::ReloadLucianSettings(std::string& error)
{
    LucianRenderingSettings settings;
    if (!RenderingSettings::LoadLucianSettings(settings, error)) return false;
    m_LucianSettings = settings;
    m_PendingShared = true;
    m_LucianModified = false;
    return true;
}
