#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct SceneDefinition;

// Debug のエディターが配置データを JSON に変換し、ファイルへ保存する。
namespace SceneDefinitionWriter
{
    // 受け取った配置から、保存時と同じ項目順の JSON データを作る。ファイルへの保存は行わない。
    nlohmann::ordered_json Encode(const SceneDefinition& definition);
    // 配置を JSON に変換し、検証後に指定ファイルへ保存する。
    bool Save(const std::string& filePath, const SceneDefinition& definition, std::string& error);
}
