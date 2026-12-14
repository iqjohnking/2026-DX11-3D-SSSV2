#pragma once

#include "Scene/SceneFlow/SceneFlowData.h"

/// 場面遷移、読み込み画面、演出スキップの共通設定を読み込む。
namespace SceneFlowLoader
{
    inline constexpr const char* kPath = "assets/settings/scene_flow.json";

    bool Load(SceneFlowData& outData, std::string& error);
#if defined(_DEBUG)
    /// transition の節だけを書き換える。ほかの節は読んだまま残す。
    bool SaveTransition(const SceneTransitionSettings& settings, std::string& message);
#endif
}
