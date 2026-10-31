#pragma once

#include <atomic>

#include <memory>
#include <string>
#include <SimpleMath.h>
#include "Graphics/Material/ModelAppearance.h"

class Skeleton;
class StaticModel;
class Shader;
struct BoundingCapsule;
struct AlphaDitherParams;

// 握持と背中収納の取り付け値。位置は各ノード基準、角度は度。調整値は assets/settings/lucian.json に置く。
struct LucianSwordSettings
{
    DirectX::SimpleMath::Vector3 GripPosition{};
    DirectX::SimpleMath::Vector3 GripRotationDegrees{};
    DirectX::SimpleMath::Vector3 BackPosition{};
    DirectX::SimpleMath::Vector3 BackRotationDegrees{};
    // 非戦闘時に背中の位置へ追従する速さ。大きいほど速い。
    float BackFollowSpeed = 0.0f;
};

// Lucian が所有する近接武器。本体から受け取った骨の姿勢へ取り付ける。
class LucianSword final
{
public:
    // 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(const Skeleton& skeleton, const LucianSwordSettings& settings, std::string& error);
    void Update(
        const DirectX::SimpleMath::Matrix& characterWorld,
        const DirectX::SimpleMath::Matrix& gripNodeModel,
        const DirectX::SimpleMath::Matrix& backNodeModel,
        bool isInCombatMode,
        float deltaTime);
    void Attack();
    void BeginFrame() { m_IsAttackWindowPassedThisFrame = m_IsAttackHitboxEnabled; }
    // 判定は剣身に沿ったカプセル。radius は動作ごとの太さ（ワールド単位）。
    void EnableAttackHitbox(float radius);
    void EndAttackHitboxWindow() { m_IsAttackHitboxEnabled = false; }
    void DisableAttackHitbox() { m_IsAttackHitboxEnabled = m_IsAttackWindowPassedThisFrame = false; }
    // 有効な攻撃フレームだけ true を返す。false の時は出力を変更しない。
    bool TryGetAttackCollider(BoundingCapsule& outCapsule) const;
    void Draw(const AlphaDitherParams& alphaDither);
    void DrawShadow();
    void SetOutline(const OutlineSettings& outline) { m_Appearance.Outline = outline; }
    int GetGripNodeIndex() const { return m_GripNodeIndex; }
    int GetBackNodeIndex() const { return m_BackNodeIndex; }

private:
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    ModelAppearance m_Appearance;
    LucianSwordSettings m_Settings{};
    DirectX::SimpleMath::Matrix m_World = DirectX::SimpleMath::Matrix::Identity;
    DirectX::SimpleMath::Matrix m_BackSmoothedModel = DirectX::SimpleMath::Matrix::Identity;
    int m_GripNodeIndex = -1;
    int m_BackNodeIndex = -1;
    bool m_IsBackFollowInitialized = false;
    bool m_IsAttackHitboxEnabled = false;
    // 一フレームで On と Off を通過した窓も、そのフレームの衝突判定へ渡す。
    bool m_IsAttackWindowPassedThisFrame = false;
    // 剣身の両端（剣モデルの座標）。モデルを囲む箱の最も長い軸に沿って、柄頭から切っ先まで。
    DirectX::SimpleMath::Vector3 m_BladeLocalStart{};
    DirectX::SimpleMath::Vector3 m_BladeLocalEnd{};
    float m_AttackHitboxRadius = 0.0f;
    DirectX::SimpleMath::Matrix m_CharacterWorld = DirectX::SimpleMath::Matrix::Identity;
};
