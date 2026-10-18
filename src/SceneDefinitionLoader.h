#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "SceneDefinition.h"

// ゲームとエディターが共用する、ステージ配置の読み込み処理。
namespace SceneDefinitionLoader
{
    // JSON データを検証して配置へ変換する。失敗時は出力を変更しない。
    bool Decode(const nlohmann::json& document, SceneDefinition& outDefinition, std::string& error);
    // 指定ファイルから JSON を読み込み、Decode で配置へ変換する。
    bool Load(const std::string& filePath, SceneDefinition& outDefinition, std::string& error);
}
