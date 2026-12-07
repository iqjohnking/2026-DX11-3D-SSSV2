#pragma once

#include <optional>
#include <string>

#include "Graphics/Model/ModelData.h"

/// Assimp から既存の静的モデルと骨格モデルのデータを作る。
namespace AssimpModelLoader
{
/// モデルを読み込む時に適用する変換オプション。
struct ImportOptions
{
    std::string TextureDirectory;    // 空の場合はモデルのあるフォルダを使用する。
    bool IsNodeTransformBakingEnabled = false; // ノード変換を頂点へ焼き込む。
#if defined(_DEBUG)
    bool IsReportWritingEnabled = false;        // 指定時だけモデルの隣に .assimp.txt を出力する。
#endif
};

// GPU の初期化は不要。成功時は独立したデータを返し、失敗時は error に理由を格納する。
// 呼び出しごとに Importer を生成するため、前に取得した結果を書き換えない。
std::optional<ModelData> Load(
    const std::string& filename,
    std::string& error,
    const ImportOptions& options = {});
}
