#pragma once

#include <string>
#include "Cutscene/CutsceneDefinition.h"

/// assets/cutscene/<id>.json の読み書き。扉など場面の物を指す名前は、場面の読み込み側が確かめる。
namespace CutsceneLoader
{
    bool Load(const std::string& id, CutsceneDefinition& outDefinition, std::string& error);
#if defined(_DEBUG)
    /// 読み込みと同じ規則で確かめてから書く。
    bool Save(const CutsceneDefinition& definition, std::string& error);
#endif
}
