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

/// Lucian の見た目を補う。スカートと耳の揺れ、子機を掴んだ時と走って曲がる時の傾きを持つ。
/// 弓を構える間は、横向きの素材の頭を正面へ向ける。
/// 走行の傾きは足の IK の前、耳とスカートは IK の後に更新する。
/// world は回転攻撃の傾きを含む主役の行列。isGripActive は子機を左手で掴んでいる間だけ true（Lucian が判定する）。
class LucianSecondaryMotion final
{
public:
    /// スカートのメッシュ・骨・脚の節点と耳の骨を探す。handNodeIndex は子機を掴む手で、傾きの支点に使う。
    bool Initialize(const SkinnedModel& model, const LucianSkirtSettings& skirt, const BoneSpringSettings& ear,
        const LucianDroneHoldSwaySettings& droneHoldSway, const LucianRunLeanSettings& runLean, int handNodeIndex, std::string& error);

    /// 掴んでいる間だけ、移動で変わった水平速度の分だけ傾きを溜める。離すと傾きを捨てる。
    void UpdateDroneHoldSway(bool isGripActive, const DirectX::SimpleMath::Vector3& velocityBeforeMovement,
        const DirectX::SimpleMath::Vector3& velocityAfterMovement, float deltaTime);
    /// 左手を支点に表示だけを傾ける行列。掴んでいなければ単位行列。
    DirectX::SimpleMath::Matrix GetDroneHoldSwayOffset(const LucianAnimationController& animation,
        const DirectX::SimpleMath::Matrix& world, bool isGripActive) const;

    /// 接地して走りながら曲がる時に、腰と背骨へ傾きを加える。Foot IK より先に呼ぶ。
    void UpdateRunLean(LucianAnimationController& animation, bool isGroundRunning,
        float horizontalSpeed, float moveTurnRadians, float deltaTime);

    /// 子機の光線の素材は体を横へ開いて構え、頭も横を向いたままなので、首と頭を主役の正面へ向ける。耳より先に呼ぶ。
    void UpdateHeadAim(LucianAnimationController& animation, float deltaTime);

    /// 耳、スカートの順に揺らす。耳は頭の最終姿勢、スカートは足の最終姿勢を使う。
    void Update(LucianAnimationController& animation, const DirectX::SimpleMath::Matrix& world,
        const DirectX::SimpleMath::Vector3& scale, bool isGripActive, float deltaTime);
    /// 位置を飛ばした時など、揺れと走行の傾きを戻す。
    void ResetMotion();
    /// 布と骨のばねを切り替える。切り替えた時だけスカートの揺れを止める。
    void SetSkirtBoneSpringEnabled(bool isEnabled);
    bool IsSkirtBoneSpringEnabled() const { return m_IsSkirtBoneSpringEnabled; }

    /// 布の変形結果を描画するメッシュを借用で返す。使える変形結果がなければ nullptr。
    const MeshRenderer* GetSkirtRenderMesh() const { return m_SkirtCloth.GetRenderMesh(); }
    std::size_t GetSkirtMeshIndex() const { return m_SkirtMeshIndex; }

#if defined(_DEBUG)
    // 調整値だけを差し替え、布と骨の構成は作り直さない。
    const LucianSkirtSettings& GetSkirtSettings() const { return m_SkirtSettings; }
    void SetSkirtSettings(const LucianSkirtSettings& settings);
    const BoneSpringSettings& GetEarSpringSettings() const { return m_EarSprings[0].GetSettings(); }
    void SetEarSpringSettings(const BoneSpringSettings& settings);
    const LucianRunLeanSettings& GetRunLeanSettings() const { return m_RunLeanSettings; }
    void SetRunLeanSettings(const LucianRunLeanSettings& settings);
    const LucianDroneHoldSwaySettings& GetDroneHoldSwaySettings() const { return m_DroneHoldSwaySettings; }
    void SetDroneHoldSwaySettings(const LucianDroneHoldSwaySettings& settings) { m_DroneHoldSwaySettings = settings; }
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
    LucianRunLeanSettings m_RunLeanSettings{};
    float m_RunLeanDegrees = 0.0f;
    // 頭を正面へ向ける割合。0 は素材のまま、1 は正面。
    float m_HeadAimWeight = 0.0f;
    int m_NeckNodeIndex = -1;
    int m_HeadNodeIndex = -1;
    int m_HipsNodeIndex = -1;
    int m_SpineNodeIndex = -1;
};
