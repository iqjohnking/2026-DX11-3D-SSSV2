#pragma once

#include <memory>
#include <string>
#include <vector>
#include "Camera/CameraInteractionState.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Object/ObjectBase.h"
#include "Object/Terrain/StageBuildingCollisionLoader.h"

class Shader;
class StaticModel;

// 建物の描画と、建物の形に合わせた複数の箱による地形衝突を持つ。形状（箱・斜面）は assets/settings/building_colliders.json から読む。
class StageBuilding final : public ObjectBase
{
public:
    // モデル数（building_01 〜 building_14）。配置の読み込みと編集画面の範囲もこの値を使う。
    static constexpr int kModelCount = 14;
    explicit StageBuilding(int modelIndex);
    // 配置の下見でも同じ共有モデルを使えるよう、番号からモデルを読む。
    static std::shared_ptr<const StaticModel> LoadModel(int modelIndex, std::string& error);
    bool Initialize(std::string& error, bool isCollisionEnabled);
    void OnTransformApplied() override;
    void Draw() override;
    void DrawShadow() override;
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    int GetModelIndex() const { return m_ModelIndex; }

private:
    void UpdateCollision();
    int m_ModelIndex;
    // モデル座標の衝突形状。GetColliders() と同じ順に並ぶ。
    std::vector<StageBuildingCollisionShape> m_CollisionShapes;
    CameraInteractionState m_CameraInteraction;
    ModelAppearance m_Appearance;
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Shader> m_ShadowShader;
    std::shared_ptr<const Texture> m_Texture;
};
