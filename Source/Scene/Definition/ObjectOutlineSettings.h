#pragma once

#include <array>
#include <cstddef>
#include "Graphics/Material/OutlineSettings.h"
#include "Scene/Definition/SceneObjectType.h"

// オブジェクトの class ごとの外輪郭。同じ class のオブジェクトはすべて同じ設定を共有する。
// 配置オブジェクトは SceneObjectType で引き、Lucian が持つ剣とドローンは個別の欄に置く。
struct ObjectOutlineSettings
{
    std::array<OutlineSettings, kSceneObjectTypeCount> Types{};
    OutlineSettings LucianSword;
    OutlineSettings LucianDrone;

    OutlineSettings& Get(SceneObjectType type) { return Types[static_cast<std::size_t>(type)]; }
    const OutlineSettings& Get(SceneObjectType type) const { return Types[static_cast<std::size_t>(type)]; }
    bool operator==(const ObjectOutlineSettings& other) const
    {
        return Types == other.Types && LucianSword == other.LucianSword && LucianDrone == other.LucianDrone;
    }
};
