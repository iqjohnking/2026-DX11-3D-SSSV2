#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct SceneDefinition;

/// Debug のエディターが配置データを JSON に変換し、ファイルへ保存する。
namespace SceneDefinitionWriter
{
    /// 配置を、Save でも使う順序付きの JSON データに変換する。
    nlohmann::ordered_json Encode(const SceneDefinition& definition);
    /// 配置を JSON に変換して検証する。保存先に元のファイルがある場合は、それも読み込めることを確かめてから書き換える。
    bool Save(const std::string& filePath, const SceneDefinition& definition, std::string& error);
}
