#pragma once

#include <array>

/// 見た目だけを持つ。表示名は assets/settings/ui_text.csv、動作の条件と入力の割り当ては別の場所にある。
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
};
