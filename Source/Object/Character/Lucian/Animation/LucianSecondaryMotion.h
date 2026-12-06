#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <SimpleMath.h>

#include "Graphics/Animation/BoneSpringChain.h"
#include "Graphics/Animation/SkirtCloth.h"
#include "Object/Character/Lucian/Data/LucianCharacterData.h"

class SkinnedModel;
class MeshRenderer;
class LucianAnimationController;

// Lucian の見た目だけの揺れ。スカート（布か骨のばね）、耳のばね、子機を掴んだ時の体の傾きを持つ。
// 動画と足の IK で骨姿勢が確定した後に呼ぶ。当たり判定と移動には影響しない。
// world は回転攻撃の傾きを含む主役の行列。isGripActive は子機を左手で掴んでいる間だけ true（Lucian が判定する）。
class LucianSecondaryMotion final
{
public:
    // スカートのメッシュ・骨・脚の節点と耳の骨を探す。handNodeIndex は子機を掴む手で、傾きの支点に使う。
    bool Initialize(const SkinnedModel& model, const LucianSkirtSettings& skirt, const BoneSpringSettings& ear,
        const LucianDroneHoldSwaySettings& droneHoldSway, int handNodeIndex, std::string& error);

    // 掴んでいる間だけ、移動で変わった水平速度の分だけ傾きを溜める。離すと傾きを捨てる。
    void UpdateDroneHoldSway(bool isGripActive, const DirectX::SimpleMath::Vector3& velocityBeforeMovement,
        const DirectX::SimpleMath::Vector3& velocityAfterMovement, float deltaTime);
    // 左手を支点に表示だけを傾ける行列。掴んでいなければ単位行列。
    DirectX::SimpleMath::Matrix GetDroneHoldSwayOffset(const LucianAnimationController& animation,
        const DirectX::SimpleMath::Matrix& world, bool isGripActive) const;

    // 耳、スカートの順に揺らす。耳は頭の最終姿勢、スカートは足の最終姿勢を使う。
    void Update(LucianAnimationController& animation, const DirectX::SimpleMath::Matrix& world,
        const DirectX::SimpleMath::Vector3& scale, bool isGripActive, float deltaTime);
    // 位置を飛ばした時など、スカートと耳の揺れを止める。
    void ResetMotion();
    // 布と骨のばねを切り替える。切り替えた時だけスカートの揺れを止める。
    void SetSkirtBoneSpringEnabled(bool isEnabled);
    bool IsSkirtBoneSpringEnabled() const { return m_IsSkirtBoneSpringEnabled; }

    // 布を使う間だけ有効な、スカートの描画用メッシュ。
    const MeshRenderer* GetSkirtRenderMesh() const { return m_SkirtCloth.GetRenderMesh(); }
    std::size_t GetSkirtMeshIndex() const { return m_SkirtMeshIndex; }

#if defined(_DEBUG)
    // 調整値だけを差し替え、布と骨の構成は作り直さない。
    const LucianSkirtSettings& GetSkirtSettings() const { return m_SkirtSettings; }
    void SetSkirtSettings(const LucianSkirtSettings& settings);
    const BoneSpringSettings& GetEarSpringSettings() const { return m_EarSprings[0].GetSettings(); }
    void SetEarSpringSettings(const BoneSpringSettings& settings);
#endif

private:
    void UpdateEarSprings(LucianAnimationController& animation, const DirectX::SimpleMath::Matrix& world, bool isGripActive, float deltaTime);
    void UpdateSkirt(LucianAnimationController& animation, const DirectX::SimpleMath::Matrix& world,
        const DirectX::SimpleMath::Vector3& scale, bool isGripActive, float deltaTime);
    void ResetSkirtMotion();

    // 共有モデルは変更せず、各 Lucian がスカートの粒子と更新用 GPU メッシュを持つ。
    SkirtCloth m_SkirtCloth;
    // スカートの左右 4 本ずつの骨の揺れ。布と同時には使わない。
    std::array<BoneSpringChain, 8> m_SkirtSprings;
    LucianSkirtSettings m_SkirtSettings{};
    bool m_IsSkirtBoneSpringEnabled = false;
    std::size_t m_SkirtMeshIndex = 0;
    // 左右それぞれ、股・膝・足首のノード番号。
    std::array<int, 6> m_SkirtLegNodeIndices{{-1, -1, -1, -1, -1, -1}};
    // 左右の耳の揺れ。各 Lucian が揺れの状態を持つ。
    std::array<BoneSpringChain, 2> m_EarSprings;
    LucianDroneHoldSwaySettings m_DroneHoldSwaySettings{};
    DirectX::SimpleMath::Vector3 m_DroneHoldSwayImpulse{};
    DirectX::SimpleMath::Vector3 m_DroneHoldSway{};
    int m_HandNodeIndex = -1;
};
