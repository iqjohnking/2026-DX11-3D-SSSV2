#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

struct SceneDefinition;
struct CutsceneDefinition;

/// ゲームとエディターが共用する、ステージ配置の読み込み処理。
namespace SceneDefinitionLoader
{
#if defined(_DEBUG)
    std::vector<std::string> ListStages(std::string& error);
#endif
    /// JSON データを検証して配置へ変換する。失敗時は出力を変更しない。
    bool Decode(const nlohmann::json& document, const std::string& stagePath, SceneDefinition& outDefinition, std::string& error);
    /// 本編の開始時だけ設定からステージを選び、編集用に読み込み元も返す。
    bool LoadMainStage(std::string& outPath, SceneDefinition& outDefinition, std::string& error);
    /// 指定ファイルから JSON を読み込み、Decode で配置へ変換する。
    bool Load(const std::string& filePath, SceneDefinition& outDefinition, std::string& error);
}
