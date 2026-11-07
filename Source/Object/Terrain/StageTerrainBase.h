#pragma once

#include "Graphics/Material/ModelAppearance.h"

#include <memory>
#include <string>

#include "Object/ObjectBase.h"
#include "Graphics/Model/StaticModel.h"

class MeshBase;
class Shader;
class Texture;

// 地形の共通描画資源と更新順序を持つ抽象基底。
// 派生側が形状と衝突範囲を選び、接地・重力・移動の補正はキャラクター側が行う。
class StageTerrainBase : public ObjectBase
{
public:
    // カメラとの関係（Block か Fade か）。地形の Stage Collider に保存する。
    void SetCameraObstacleMode(CameraObstacleMode mode);
    // 遮っている間は targetOpacity へ、そうでなければ 1 へ、毎秒の率で近づける。
    void UpdateCameraFade(bool isOccluding, float targetOpacity, float fadeRate, float restoreRate, float deltaTime);
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    bool Initialize(std::string& error);
    void SetTransform(const Transform& transform) final override;
    void Update(float deltaTime) final override;
    void Draw() final override;
    void DrawShadow() override;

protected:
    explicit StageTerrainBase(const DirectX::SimpleMath::Color& color);
    // 派生地形が持つ CPU メッシュを参照する。移動では GPU バッファを作り直さない。
    virtual const MeshBase& GetMesh() const = 0;
    virtual void UpdateCollision() = 0;
    // 原寸の変更時だけ描画モデルを再生成し、Transform の拡大率は維持する。
    bool RebuildModel(const MeshBase& sourceMesh, std::string& error);
    // 地形は直立させ、正の拡大率と Yaw を描画・衝突で共用する。
    virtual void NormalizeTransform();
    Collider* GetTerrainCollider() { return FindCollider(m_TerrainColliderId); }
    static float PositiveDimension(float value);

private:
    float m_CameraOpacity = 1.0f;
    ModelAppearance m_Appearance;
    ColliderId m_TerrainColliderId;
    DirectX::SimpleMath::Color m_Color;
    StaticModel m_Model;
    std::shared_ptr<const Texture> m_TerrainTexture;
    std::shared_ptr<const Shader> m_Shader;
};
