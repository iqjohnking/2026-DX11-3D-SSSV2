#pragma once

#include <string>
#include "Object/Character/Lucian/Data/LucianSwordTrailSettings.h"

/// 剣の軌跡の設定を読み込む。失敗時は false と理由を返し、出力を変更しない。
namespace LucianSwordTrailLoader
{
    constexpr const char* kPath = "assets/settings/sword_trails.json";

    /// Light／Medium／Heavy の三つは必ず揃っている。それ以外の名前は、Actionの swordTrail から指定する軌跡。
    bool Load(LucianSwordTrailStyleSet& outStyles, std::string& error);
#if defined(_DEBUG)
    /// 屈折の強さと明るさだけを保存する。
    bool SaveRefraction(const LucianSwordTrailStyleSet& styles, std::string& error);
#endif
}
