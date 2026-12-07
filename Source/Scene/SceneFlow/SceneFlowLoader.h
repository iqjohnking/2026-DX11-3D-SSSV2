#pragma once

#include "Scene/SceneFlow/SceneFlowData.h"

/// 場面遷移、読み込み画面、演出スキップの共通設定を読み込む。
namespace SceneFlowLoader
{
    inline constexpr const char* kPath = "assets/settings/scene_flow.json";

    bool Load(SceneFlowData& outData, std::string& error);
}
