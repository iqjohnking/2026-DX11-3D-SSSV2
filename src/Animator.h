#pragma once

#include <memory>
#include "AnimationClip.h"
#include "Skeleton.h"
#include "SkinningConstants.h"

// 一体分の CPU 再生状態。共有モデルや GPU リソースには姿勢を書き込まない。
class Animator final
{
public:
    bool Initialize(const Skeleton& skeleton);
    void Play(std::shared_ptr<const AnimationClip> clip, bool loop = true, float speed = 1.0f);
    void BlendTo(std::shared_ptr<const AnimationClip> clip, float blendSeconds,
                 bool loop = true, float speed = 1.0f);
    void Update(float deltaTime);
    const std::vector<DirectX::SimpleMath::Matrix>& GetBoneMatrices() const { return m_BoneMatrices; }
    // 装備の取り付けに使うモデル空間の姿勢。スキニング用 Offset は含めない。
    DirectX::SimpleMath::Matrix GetNodeModelMatrix(int nodeIndex) const;
    // 混合中は切り替え先の再生時間を返す。
    double GetTime() const { return m_Time; }
    float GetNormalizedTime() const;
    bool IsBlending() const { return m_BlendDuration > 0.0f; }
    float GetBlendProgress() const;
    bool IsPlaybackFinished() const;
private:
    // 所有者はモデルの shared_ptr を Animator より長く保持する。
    const Skeleton* m_Skeleton = nullptr;
    std::shared_ptr<const AnimationClip> m_Clip;
    std::vector<DirectX::SimpleMath::Matrix> m_FallbackLocals, m_Locals, m_Globals, m_BoneMatrices;
    double m_Time = 0.0;
    float m_Speed = 1.0f;
    bool m_Loop = true;
    std::shared_ptr<const AnimationClip> m_SourceClip;
    std::vector<DirectX::SimpleMath::Matrix> m_SourceLocals;
    double m_SourceTime = 0.0;
    float m_SourceSpeed = 1.0f;
    bool m_SourceLoop = true;
    float m_BlendTime = 0.0f;
    float m_BlendDuration = 0.0f;
};
