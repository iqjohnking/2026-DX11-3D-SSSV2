#pragma once

#include <array>
#include <string>
#include "Object/Character/ActionHint.h"

// 見た目と表示名だけを持つ。動作の条件や入力の割り当ては保存しない。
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
    // 入力元の表示名。並びは InputSource の Space 以降と同じ。文字キーはキー文字をそのまま使う。
    std::array<std::wstring, 6> InputNames;
    // 行は「名称 + Prefix + 入力元を Separator で連結 + Suffix + 長押し表記」の順に組み立てる。
    std::wstring BindingPrefix;
    std::wstring BindingSeparator;
    std::wstring BindingSuffix;
};
