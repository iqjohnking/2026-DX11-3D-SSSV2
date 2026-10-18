#pragma once

#include <memory>
#include <string>
#include <SimpleMath.h>
#include "ModelAppearance.h"

class Skeleton;
class StaticModel;
class Shader;
struct CollisionBoundingSphere;
struct AlphaDitherParams;

// Lucian が所有する近接武器。本体から受け取った骨の姿勢へ取り付ける。
class LucianSword final
{
public:
    bool Initialize(const Skeleton& skeleton, std::string& error);
    void Update(
        const DirectX::SimpleMath::Matrix& characterWorld,
        const DirectX::SimpleMath::Matrix& gripNodeModel,
        const DirectX::SimpleMath::Matrix& backNodeModel,
        bool inCombatMode,
        float deltaTime);
    void Attack();
    void BeginFrame() { m_AttackWindowPassedThisFrame = m_AttackHitboxEnabled; }
    void EnableAttackHitbox(const DirectX::SimpleMath::Vector3& localCenter, float radius);
    void EndAttackHitboxWindow() { m_AttackHitboxEnabled = false; }
    void DisableAttackHitbox() { m_AttackHitboxEnabled = m_AttackWindowPassedThisFrame = false; }
    // 有効な攻撃フレームだけ true を返す。false の時は出力を変更しない。
    bool TryGetAttackCollider(CollisionBoundingSphere& outSphere) const;
    void Draw(const AlphaDitherParams& alphaDither);
    void DrawShadow();
    int GetGripNodeIndex() const { return m_GripNodeIndex; }
    int GetBackNodeIndex() const { return m_BackNodeIndex; }

private:
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    ModelAppearance m_Appearance;
    DirectX::SimpleMath::Matrix m_World = DirectX::SimpleMath::Matrix::Identity;
    DirectX::SimpleMath::Matrix m_BackSmoothedModel = DirectX::SimpleMath::Matrix::Identity;
    int m_GripNodeIndex = -1;
    int m_BackNodeIndex = -1;
    bool m_BackFollowInitialized = false;
    bool m_AttackHitboxEnabled = false;
    // 一フレームで On と Off を通過した窓も、そのフレームの衝突判定へ渡す。
    bool m_AttackWindowPassedThisFrame = false;
    DirectX::SimpleMath::Vector3 m_AttackHitboxLocalCenter{};
    float m_AttackHitboxRadius = 0.0f;
    DirectX::SimpleMath::Matrix m_CharacterWorld = DirectX::SimpleMath::Matrix::Identity;
};
