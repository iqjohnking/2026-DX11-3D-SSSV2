#pragma once

#include <memory>
#include <span>
#include <string>
#include <vector>
#include "Object/Terrain/BuildingDust.h"
#include "Camera/CameraInteractionState.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Object/ObjectBase.h"
#include "Object/Terrain/StageBuildingCollisionLoader.h"

class Shader;
class StaticModel;

/// 建物を描画する。衝突が有効なら assets/settings/building_colliders.json の箱・斜面を地形の当たり判定に使う。
class StageBuilding final : public ObjectBase
{
public:
    /// モデル数（building_01 〜 building_14）。配置の読み込みと編集画面の範囲もこの値を使う。
    static constexpr int kModelCount = 14;
    explicit StageBuilding(int modelIndex);
    /// 配置の下見でも同じ共有モデルを使えるよう、番号からモデルを読む。
    static std::shared_ptr<const StaticModel> LoadModel(int modelIndex, std::string& error);
    bool Initialize(std::string& error, bool isCollisionEnabled);
    void SetDustSettings(const BuildingDustSettings& settings) { m_Dust.SetSettings(settings); }
    void OnTransformApplied() override;
    /// 砂地に完全に埋まった衝突形状だけを無効にする。建物が動くと全て有効に戻るため、建物と地面の配置が決まった後に呼ぶ。
    void UpdateBuriedColliders(std::span<const HeightfieldCollider> grounds);
    void Draw() override;
    void DrawShadow() override;
#if defined(_DEBUG)
    bool GetEditorModelBounds(BoundingBoxAABB& outBounds, DirectX::SimpleMath::Matrix& outWorld) const override;
#endif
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
    BuildingDust m_Dust;
};
