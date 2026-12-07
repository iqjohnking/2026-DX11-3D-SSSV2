#pragma once

#include <array>
#include <string>
#include "Object/Character/ActionHint.h"

/// 見た目と表示名だけを持つ。動作の条件や入力の割り当ては保存しない。
struct ActionHintsDefinition
{
    float ReferenceWidth = 0.0f;
    float ReferenceHeight = 0.0f;
    float Width = 0.0f;
    float Right = 0.0f;
    float Top = 0.0f;
    float FontSize = 0.0f;
    float RowHeight = 0.0f;
    float RowGap = 0.0f;
    float ShadowOffset = 0.0f;
    std::array<float, 4> Color{};
    std::array<float, 4> ShadowColor{};
    std::array<std::wstring, static_cast<std::size_t>(ActionHintId::Count)> Labels;
    std::wstring HoldSuffix;
};
