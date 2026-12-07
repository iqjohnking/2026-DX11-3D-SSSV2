#pragma once

#include <cstdint>
#include <string>
#include "Object/Character/Lucian/Action/LucianActionSettings.h"

class LucianCharacter;

/// Debug 専用。編集稿と操作予約を持ち、ImGui の描画中にはゲームの状態を変えない。
class LucianSettingsEditor final
{
public:
    enum class Command { None, ApplyActionSettings, SaveActionSettings, ReloadActionSettings, ApplyAnimationDefinitions, SaveAnimationDefinitions, ReloadAnimationDefinitions };
    void Initialize(const LucianCharacter& character);
    void Request(Command command, std::uint64_t owner);
    void Update();
    bool IsPending() const { return m_Command != Command::None; }
    LucianActionSettingsSet ActionSettings;
    LucianAnimationDefinitionSet AnimationDefinitions;
    bool IsActionSettingsModified = false;
    bool IsAnimationDefinitionsModified = false;
    std::string Message;

private:
    bool m_IsInitialized = false;
    std::uint64_t m_Owner = 0;
    Command m_Command = Command::None;
};
