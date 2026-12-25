#pragma once

#include <span>
#include <vector>
#include "Graphics/Material/AlphaDitherParams.h"
#include "Graphics/Model/SkinnedModel.h"

class Shader;
class StaticModel;
class SkinningPalette;
struct CameraInteractionSettings;

/// 一回の描画に使う値。ゲーム状態や GPU 資源は持たない。
struct ModelDrawSettings
{
    AlphaDitherParams AlphaDither;
    float CameraOpacity = 1.0f;
    bool IsDoubleSided = false;
    bool IsTextureColorUsed = false;
};

/// 現在の頭部姿勢から作る顔 SDF の入力。画像は描画中だけ借用する。
struct FaceSDFDrawData
{
    DirectX::SimpleMath::Vector3 Forward{};
    DirectX::SimpleMath::Vector3 Right{};
    DirectX::SimpleMath::Vector3 Up{};
    DirectX::SimpleMath::Vector3 ShadowOrigin{};
    const Texture* Image = nullptr;
    // 基本色と同じ UV で、白い所は MAT_FaceSDF 以外の材質でも顔として SDF で陰影を付ける（目など）。外輪郭は描かない。
    const Texture* Mask = nullptr;
    bool IsCastShadowEnabled = false;
    float ShadowSampleOffset = 0.0f;
    // あごの輪郭線の幅の倍率。
    float OutlineScale = 1.0f;
};

/// オブジェクトから受け取った値を GPU へ設定し、モデルを描く。
namespace ModelRenderer
{
    ModelDrawSettings GetObjectDrawSettings(const CameraInteractionSettings& interaction, float cameraOpacity);
    void Draw(const StaticModel& model, const Shader& shader,
        const DirectX::SimpleMath::Matrix& world, const ModelAppearance& appearance, const ModelDrawSettings& settings);
    void Draw(const SkinnedModel& model, const Shader& shader,
        const DirectX::SimpleMath::Matrix& world, const ModelAppearance& appearance, const ModelDrawSettings& settings,
        const SkinningPalette& palette, const std::vector<DirectX::SimpleMath::Matrix>& bones,
        std::span<const SkinnedMeshReplacement> replacements = {}, const FaceSDFDrawData& face = {});
    /// 共通状態は一度だけ設定し、本体と外輪郭は姿勢ごとに描く。
    void DrawCopies(const StaticModel& model, const Shader& shader,
        const DirectX::SimpleMath::Matrix& localTransform, std::span<const DirectX::SimpleMath::Matrix> poses,
        const ModelAppearance& appearance, const ModelDrawSettings& settings);
    void DrawShadow(const StaticModel& model, const Shader& shader, const DirectX::SimpleMath::Matrix& world);
    /// テクスチャ付きの陰影を指定のシェーダーで描く。呼び出し前の PS は描画後に戻す。
    void DrawShadow(const StaticModel& model, const Shader& shader,
        const DirectX::SimpleMath::Matrix& world, const Texture& texture);
    void DrawCopiesShadow(const StaticModel& model, const Shader& shader,
        const DirectX::SimpleMath::Matrix& localTransform, std::span<const DirectX::SimpleMath::Matrix> poses);
    void DrawShadow(const SkinnedModel& model, const Shader& shader, const DirectX::SimpleMath::Matrix& world,
        const SkinningPalette& palette, const std::vector<DirectX::SimpleMath::Matrix>& bones,
        std::span<const SkinnedMeshReplacement> replacements = {}, bool isDoubleSided = false);
}
