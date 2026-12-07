#pragma once

#include <string>

struct aiScene;

/// インポートしたモデルの状態を診断用のテキストへ出力する。
namespace AssimpSceneReport
{
    /// モデルのファイル名に .assimp.txt を付けた場所へレポートを書き出す。
    bool Write(
        const aiScene* scene,
        const std::string& modelPath,
        unsigned int postProcessFlags);
}
