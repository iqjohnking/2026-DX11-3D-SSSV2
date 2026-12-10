#pragma once

#include "Graphics/Material/ModelAppearance.h"

#include <memory>
#include <string>

#include "Camera/CameraInteractionState.h"
#include "Object/ObjectBase.h"
#include "Object/Terrain/BuildingDust.h"
#include "Graphics/Model/StaticModel.h"
#include "Object/Terrain/TerrainBlendSettings.h"

class MeshBase;
class Shader;
class Texture;

/// 地形の共通描画資源と更新順序を持つ抽象基底。
/// 派生側が形状と衝突範囲を選び、接地・重力・移動の補正はキャラクター側が行う。
class StageTerrainBase : public ObjectBase
{
public:
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    bool Initialize(std::string& error, const std::string& texturePath = {}, const TerrainBlendSettings* blend = nullptr,
        const TerrainEffectToggles& effects = {}, bool isAlphaCutout = false);
#if defined(_DEBUG)
    void SetVisualEffects(const TerrainBlendSettings& blend, const TerrainEffectToggles& effects);
#endif
    void SetCollisionEnabled(bool isEnabled);
    void SetDustSettings(const BuildingDustSettings& settings) { m_Dust.SetSettings(settings); }
    void OnTransformApplied() final override;
    void Update(float deltaTime) final override;
    void Draw() final override;
    void DrawShadow() override;
#if defined(_DEBUG)
    bool GetEditorModelBounds(BoundingBoxAABB& outBounds, DirectX::SimpleMath::Matrix& outWorld) const override;
#endif
    void DrawAt(const DirectX::SimpleMath::Matrix& world, const Collider* collider);
    void DrawShadowAt(const DirectX::SimpleMath::Matrix& world);
    /// 地形のカメラ設定とフェード状態を借用で返す。それぞれの機能は設定で切り替えられる。
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }

protected:
    explicit StageTerrainBase(const DirectX::SimpleMath::Color& color);
    /// 派生地形が持つ CPU メッシュを参照する。移動では GPU バッファを作り直さない。
    virtual const MeshBase& GetMesh() const = 0;
    virtual void UpdateCollision() = 0;
    /// CPU メッシュから描画モデルを作り直す。テクスチャの準備前は生成を保留し、Transform の拡縮は変更しない。
    bool RebuildModel(const MeshBase& sourceMesh, std::string& error);
    void ShareModelFrom(const StageTerrainBase& source) { m_Model = source.m_Model; }
    /// 正の拡大率と回転を描画・衝突で共用する。直立が前提の形は IsYawOnly で傾きを消す。
    virtual void NormalizeTransform();
    virtual bool IsYawOnly() const { return false; }
    Collider* GetTerrainCollider() { return FindCollider(m_TerrainColliderId); }
    static float PositiveDimension(float value);

private:
    CameraInteractionState m_CameraInteraction;
    ModelAppearance m_Appearance;
    ColliderId m_TerrainColliderId;
    DirectX::SimpleMath::Color m_Color;
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Texture> m_TerrainTexture;
    std::shared_ptr<const Texture> m_BlendTexture;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_BlendBuffer;
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Shader> m_CutoutShadowShader;
    BuildingDust m_Dust;
};
