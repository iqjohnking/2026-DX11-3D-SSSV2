#include "Tools/Editor/Character/LucianSettingsEditor.h"

#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/ObjectManager.h"

// ===== 準備 =====

void LucianSettingsEditor::Initialize(const LucianCharacter& character)
{
    // 選択や場面が変わっても未保存の編集稿は捨てない。Apply で選択中の Lucian へ反映する。
    if (m_IsInitialized) return;

    ActionSettings = character.GetActionSettings();
    AnimationDefinitions = character.GetAnimationDefinitions();
    m_IsInitialized = true;
}

// ===== 毎フレーム =====

void LucianSettingsEditor::Update()
{
    if (!IsPending()) return;

    const Command command = m_Command;
    m_Command = Command::None;
    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    LucianCharacter* character = objects ? dynamic_cast<LucianCharacter*>(objects->FindObject(m_Owner)) : nullptr;
    if (!character)
    {
        Message = "The selected Lucian no longer exists. Select a character and try again.";
        return;
    }
    const bool isEditingActionSettings = command == Command::ApplyActionSettings || command == Command::SaveActionSettings || command == Command::ReloadActionSettings;
    LucianActionSettingsSet actionSettingsSet = isEditingActionSettings ? ActionSettings : character->GetActionSettings();
    LucianAnimationDefinitionSet animationDefinitions = isEditingActionSettings ? character->GetAnimationDefinitions() : AnimationDefinitions;
    if (command == Command::ReloadActionSettings)
    {
        LucianCharacterData data;
        if (!LucianDataLoader::LoadCharacter(data, Message)) return;

        actionSettingsSet = std::move(data.ActionSettings);
    }
    if (command == Command::ReloadAnimationDefinitions && !LucianDataLoader::LoadAnimationDefinitions(animationDefinitions, Message)) return;

    if (!character->ApplyEditorSettings(actionSettingsSet, animationDefinitions, Message)) return;

    if (isEditingActionSettings)
    {
        ActionSettings = std::move(actionSettingsSet);
    }
    else
    {
        AnimationDefinitions = std::move(animationDefinitions);
    }
    if (command == Command::SaveActionSettings)
    {
        if (!LucianDataLoader::SaveActionSettings(ActionSettings, Message))
        {
            IsActionSettingsModified = true;
            Message = "Applied, but save failed: " + Message;
            return;
        }
        IsActionSettingsModified = false;
        Message = "Applied and saved actions to assets/settings/lucian.json.";
    }
    else if (command == Command::SaveAnimationDefinitions)
    {
        if (!LucianDataLoader::SaveAnimationDefinitions(AnimationDefinitions, Message))
        {
            IsAnimationDefinitionsModified = true;
            Message = "Applied, but save failed: " + Message;
            return;
        }
        IsAnimationDefinitionsModified = false;
        Message = "Applied and saved animations to assets/settings/lucian_animations.json.";
    }
    else if (command == Command::ReloadActionSettings)
    {
        IsActionSettingsModified = false;
        Message = "Reloaded and applied saved actions.";
    }
    else if (command == Command::ReloadAnimationDefinitions)
    {
        IsAnimationDefinitionsModified = false;
        Message = "Reloaded and applied saved animations.";
    }
    else
    {
        Message = "Applied to the selected Lucian. Save to keep these settings.";
    }
}

// ===== 細部 =====

void LucianSettingsEditor::Request(Command command, std::uint64_t owner)
{
    if (IsPending()) return;

    m_Command = command;
    m_Owner = owner;
}
