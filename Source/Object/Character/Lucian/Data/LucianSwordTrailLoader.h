#pragma once

#include <string>
#include "Object/Character/Lucian/Data/LucianSwordTrailSettings.h"

/// 剣の軌跡の設定を読み込む。失敗時は false と理由を返し、出力を変更しない。
namespace LucianSwordTrailLoader
{
    constexpr const char* kPath = "assets/settings/sword_trails.json";

    /// Light／Medium／Heavy の三つが必ず揃っている。
    bool Load(LucianSwordTrailStyleSet& outStyles, std::string& error);
}
