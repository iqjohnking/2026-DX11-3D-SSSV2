#pragma once

#include <cstdint>
#include <string>
#include <vector>

// TextureSourceとは
// AssimpModelLoaderがモデルファイルから取得した画像のパスやデータをModelData内で保持し、
// 後でGPUテクスチャを生成するTextureへ渡すための構造体。

/// GPU リソースを持たない画像の入力データ。内蔵画像のバイト列はこの構造体が所有する。
struct TextureSource
{
    enum class Kind
    {
        ExternalFile, // FilePath が UTF-8 のファイルパスを保持する。
        EncodedImage, // Bytes が PNG、JPEG、DDS などの画像ファイル全体を保持する。
        RgbaPixels,   // Bytes が Width × Height × 4 バイトの RGBA 画素を保持する。
    };

    Kind Type = Kind::ExternalFile;
    std::string Name;     // モデル内の参照名。材質が選択した一枚の画像に対応する。
    std::string FilePath;
    std::vector<unsigned char> Bytes;
    uint32_t Width = 0;
    uint32_t Height = 0;
};
