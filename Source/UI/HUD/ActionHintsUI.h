#pragma once

#include <span>
#include <string>
#include <vector>
#include "UI/HUD/ActionHintsDefinition.h"
#include "Input/InputActions.h"

class Renderer;

// GameUIManager が更新後の操作一覧を渡す。キャラクターや制御クラスは保持しない。
class ActionHintsUI final
{
public:
    bool Initialize(std::string& error);
    // 表示できなかった場合は false。呼び出し側は描画全体を止めずに記録だけ行う。
    bool Draw(Renderer& renderer, const InputActions& input, std::span<const ActionHint> hints);

private:
    void AppendBinding(const InputBindingSource& source);

    ActionHintsDefinition m_Definition;
    // 毎フレームの確保を避けるための作業用。内容は Draw の間だけ有効。
    std::vector<InputBindingSource> m_Sources;
    std::wstring m_Line;
    bool m_IsInitialized = false;
};
