#include "LucianSettingsEditor.h"

#include "LucianCharacter.h"
#include "LucianDataLoader.h"
#include "ObjectManager.h"

void LucianSettingsEditor::Initialize(const LucianCharacter& character)
{
    // 選択や場面が変わっても未保存の編集稿は捨てない。Apply で選択中の Lucian へ反映する。
    if (m_Initialized) return;
    Actions = character.GetActionSettings();
    Animations = character.GetAnimationDefinitions();
    m_Initialized = true;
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
    if (!character) { Message = "The selected Lucian no longer exists. Select a character and try again."; return; }
    const bool editsActions = command == Command::ApplyActions || command == Command::SaveActions || command == Command::ReloadActions;
    LucianActionSettingsSet actions = editsActions ? Actions : character->GetActionSettings();
    LucianAnimationDefinitionSet animations = editsActions ? character->GetAnimationDefinitions() : Animations;
    if (command == Command::ReloadActions)
    {
        LucianCharacterData data;
        if (!LucianDataLoader::LoadCharacter(data, Message)) return;
        actions = std::move(data.Actions);
    }
    if (command == Command::ReloadAnimations && !LucianDataLoader::LoadAnimations(animations, Message)) return;
    if (!character->ApplyEditorSettings(actions, animations, Message)) return;
    if (editsActions) Actions = std::move(actions);
    else Animations = std::move(animations);
    if (command == Command::SaveActions)
    {
        if (!LucianDataLoader::SaveActions(Actions, Message))
        { ActionsModified = true; Message = "Applied, but save failed: " + Message; return; }
        ActionsModified = false;
        Message = "Applied and saved actions to assets/settings/lucian.json.";
    }
    else if (command == Command::SaveAnimations)
    {
        if (!LucianDataLoader::SaveAnimations(Animations, Message))
        { AnimationsModified = true; Message = "Applied, but save failed: " + Message; return; }
        AnimationsModified = false;
        Message = "Applied and saved animations to assets/animation_settings/lucian_animations.json.";
    }
    else if (command == Command::ReloadActions)
    { ActionsModified = false; Message = "Reloaded and applied saved actions."; }
    else if (command == Command::ReloadAnimations)
    { AnimationsModified = false; Message = "Reloaded and applied saved animations."; }
    else Message = "Applied to the selected Lucian. Save to keep these settings.";
}
