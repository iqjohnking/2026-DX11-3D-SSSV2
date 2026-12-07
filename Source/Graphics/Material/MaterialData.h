#pragma once

#include <Windows.h>
#include <SimpleMath.h>

/// インポートした材質の値。GPU バッファの配置と互換性を保つため、フラグは 32 ビットで保持する。
struct MaterialData
{
    DirectX::SimpleMath::Color Ambient;  // 環境反射
    DirectX::SimpleMath::Color Diffuse;  // 拡散反射
    DirectX::SimpleMath::Color Specular; // 鏡面反射
    DirectX::SimpleMath::Color Emission; // 自発光
    float Shininess = 0.0f;             // 鏡面反射の指数
    BOOL TextureEnable = FALSE;        // GPU テクスチャを正常に作成したか
    BOOL FaceSDFEnable = FALSE;         // 顔の SDF マスクを使用するか
    BOOL Dummy = FALSE;                // GPU バッファの配置用
};
