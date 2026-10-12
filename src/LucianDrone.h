#pragma once

#include <memory>
#include <string>
#include "ModelAppearance.h"
#include "Transform.h"

class GameObjectCollection;
class StaticModel;
class Shader;

// Lucian が所有する射撃武器。入力の判断は本体が行い、姿勢を渡す。
class LucianDrone final
{
public:
    bool Initialize(std::string& error);
    void Update(const DirectX::SimpleMath::Vector3& characterPosition, float characterYaw, float deltaTime);
    // 未実装。生成した DroneProjectile の所有権を集合へ渡す。
    void Fire(GameObjectCollection& objects);
    // 未実装。切替・射撃間隔・Program の冷却は Pod 自身が管理する。
    bool TryToggleContinuousFire();
    bool TryFireProgram(GameObjectCollection& objects);
    void UpdateShooting(GameObjectCollection& objects, float deltaTime);
    bool IsContinuousFireEnabled() const { return m_ContinuousFireEnabled; }
    void StopFiring() { m_ContinuousFireEnabled = false; }
    // 掴む位置の解算に使う。キャラクターの空中状態は Lucian 本体が管理する。
    const Transform& GetTransform() const { return m_Transform; }
    void Draw();
    void DrawShadow();

private:
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    ModelAppearance m_Appearance;
    Transform m_Transform;
    bool m_TransformInitialized = false;
    bool m_ContinuousFireEnabled = false;
};
