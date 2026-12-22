#pragma once

#include <span>
#include <string>
#include "Object/Character/ActionHint.h"
#include "UI/HUD/ActionHintsDefinition.h"

class Renderer;
class GamepadIcons;
struct UiTextData;

/// GameUIManager が更新後の操作一覧を渡す。キャラクターや制御クラスは保持しない。
class ActionHintsUI final
{
public:
    bool Initialize(std::string& error);
    /// 表示できなかった場合は false。呼び出し側は描画全体を止めずに記録だけ行う。
    bool Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, std::span<const ActionHint> hints);

private:
    ActionHintsDefinition m_Definition;
    std::wstring m_Line;
    bool m_IsInitialized = false;
};
