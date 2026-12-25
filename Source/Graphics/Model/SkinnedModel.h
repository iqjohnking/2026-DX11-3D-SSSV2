#pragma once

#include <span>

#include "Graphics/Model/SkinnedModelData.h"
#include "Graphics/Model/MeshRenderer.h"
#include "Graphics/Material/ModelMaterial.h"
#include "Graphics/Material/InstanceOverride.h"
#include "Collision/CollisionGeometry.h"

class ModelAppearance;

/// 一つのメッシュを変形済みのものへ差し替える指定。一回の描画中だけ借用し、材質と画像は元のメッシュのものを使う。
struct SkinnedMeshReplacement
{
    std::size_t MeshIndex = 0;
    const MeshRenderer* Geometry = nullptr;
};

/// 共有する骨格、メッシュ、材質。再生状態と骨行列バッファは各キャラクターが持つ。
class SkinnedModel final
{
public:
    bool Create(
        const SkinnedModelData& source,
        const std::vector<std::shared_ptr<const Texture>>& textures,
        std::string& error);
    /// ワールドと外観は呼び出し元が渡す。Shader は呼び出し元で設定する。
    /// ponytail: 材質番号で画像だけを選ぶ。未指定の槽は既定画像を使う。
    void Draw(
        const DirectX::SimpleMath::Matrix& world,
        const InstanceOverride& instanceOverride,
        const std::vector<std::shared_ptr<const Texture>>& textureOverrides = {},
        std::span<const SkinnedMeshReplacement> replacements = {}) const;
    /// 外輪郭も、本体と同じ更新済みの骨行列を使う。faceOutlineScale は顔の輪郭の幅の倍率。
    void Draw(
        const DirectX::SimpleMath::Matrix& world,
        const ModelAppearance& appearance,
        std::span<const SkinnedMeshReplacement> replacements = {},
        float faceOutlineScale = 1.0f) const;
    const BoundingBoxAABB& GetLocalBounds() const { return m_LocalBounds; }
    const Skeleton& GetSkeleton() const { return m_Skeleton; }
    /// CPU 変形の初期化用。共有する元データは変更しない。
    const std::vector<SkinnedMeshData>& GetMeshes() const { return m_SourceMeshes; }
    const std::vector<std::string>& GetWarnings() const { return m_Warnings; }
    void DrawGeometry(
        const DirectX::SimpleMath::Matrix& world,
        std::span<const SkinnedMeshReplacement> replacements = {}) const;
private:
    const MeshRenderer& GetMeshRenderer(std::size_t index, std::span<const SkinnedMeshReplacement> replacements) const;
    struct Mesh { MeshRenderer Renderer; unsigned int MaterialIndex = 0; };
    BoundingBoxAABB m_LocalBounds{};
    Skeleton m_Skeleton;
    std::vector<std::string> m_Warnings;
    std::vector<Mesh> m_Meshes;
    std::vector<SkinnedMeshData> m_SourceMeshes;
    std::vector<ModelMaterial> m_Materials;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MaterialBuffer;
};
