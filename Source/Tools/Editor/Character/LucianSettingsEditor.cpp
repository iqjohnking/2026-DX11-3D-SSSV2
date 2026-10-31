#include "Tools/Editor/Character/LucianSettingsEditor.h"

#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/ObjectManager.h"

void LucianSettingsEditor::Initialize(const LucianCharacter& character)
{
    // 選択や場面が変わっても未保存の編集稿は捨てない。Apply で選択中の Lucian へ反映する。
    if (m_IsInitialized) return;
    Actions = character.GetActionSettings();
    Animations = character.GetAnimationDefinitions();
    m_IsInitialized = true;
}

void LucianSettingsEditor::Request(Command command, std::uint64_t owner)
{
    if (IsPending()) return;
    m_Command = command;
    m_Owner = owner;
}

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
    const bool isEditsActions = command == Command::ApplyActions || command == Command::SaveActions || command == Command::ReloadActions;
    LucianActionSettingsSet actions = isEditsActions ? Actions : character->GetActionSettings();
    LucianAnimationDefinitionSet animations = isEditsActions ? character->GetAnimationDefinitions() : Animations;
    if (command == Command::ReloadActions)
    {
        LucianCharacterData data;
        if (!LucianDataLoader::LoadCharacter(data, Message)) return;
        actions = std::move(data.Actions);
    }
    if (command == Command::ReloadAnimations && !LucianDataLoader::LoadAnimations(animations, Message)) return;
    if (!character->ApplyEditorSettings(actions, animations, Message)) return;
    if (isEditsActions)
    {
        Actions = std::move(actions);
    }
    else
    {
        Animations = std::move(animations);
    }
    if (command == Command::SaveActions)
    {
        if (!LucianDataLoader::SaveActions(Actions, Message))
        {
            IsActionsModified = true;
            Message = "Applied, but save failed: " + Message;
            return;
        }
        IsActionsModified = false;
        Message = "Applied and saved actions to assets/settings/lucian.json.";
    }
    else if (command == Command::SaveAnimations)
    {
        if (!LucianDataLoader::SaveAnimations(Animations, Message))
        {
            IsAnimationsModified = true;
            Message = "Applied, but save failed: " + Message;
            return;
        }
        IsAnimationsModified = false;
        Message = "Applied and saved animations to assets/animation_settings/lucian_animations.json.";
    }
    else if (command == Command::ReloadActions)
    {
        IsActionsModified = false;
        Message = "Reloaded and applied saved actions.";
    }
    else if (command == Command::ReloadAnimations)
    {
        IsAnimationsModified = false;
        Message = "Reloaded and applied saved animations.";
    }
    else
    {
        Message = "Applied to the selected Lucian. Save to keep these settings.";
    }
}
