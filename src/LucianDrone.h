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
    void Draw();

private:
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    ModelAppearance m_Appearance;
    Transform m_Transform;
    bool m_TransformInitialized = false;
};
