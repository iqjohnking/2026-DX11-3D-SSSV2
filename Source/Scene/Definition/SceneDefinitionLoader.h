#pragma once

#include <functional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

struct CutsceneDefinition;
struct SceneDefinition;
struct SceneObjectDefinition;

/// ゲームとエディターが共用する、ステージ配置の読み込み処理。
namespace SceneDefinitionLoader
{
#if defined(_DEBUG)
    std::vector<std::string> ListStages(std::string& error);
    /// objects の一件だけを検証して変換する。問題があれば例外を投げる。
    SceneObjectDefinition DecodeObject(const nlohmann::json& object);
    /// 検証済みの演出を ID で取り出す処理。引数は CutsceneLoader::Load と同じ。
    using CutsceneSource = std::function<bool(const SceneDefinition& stage, const std::string& id, CutsceneDefinition& outDefinition, std::string& error)>;
    /// 編集のたびに読み直さないよう、検証済みの物件と演出を受け取って Decode と同じ検証をする。JSON の objects は読まない。
    bool DecodeEdited(const nlohmann::json& document, const std::vector<SceneObjectDefinition>& objects, const CutsceneSource& loadCutscene,
        const std::string& stagePath, SceneDefinition& outDefinition, std::string& error);
#endif
    /// JSON データを検証して配置へ変換する。失敗時は出力を変更しない。
    bool Decode(const nlohmann::json& document, const std::string& stagePath, SceneDefinition& outDefinition, std::string& error);
    /// 本編の開始時だけ設定からステージを選び、編集用に読み込み元も返す。
    bool LoadMainStage(std::string& outPath, SceneDefinition& outDefinition, std::string& error);
    /// 指定ファイルから JSON を読み込み、Decode で配置へ変換する。
    bool Load(const std::string& filePath, SceneDefinition& outDefinition, std::string& error);
}
