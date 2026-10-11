#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include "Animator.h"

using namespace DirectX::SimpleMath;

bool Near(const Matrix& actual, const Matrix& expected)
{
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            if (!std::isfinite(actual.m[row][column]) ||
                std::abs(actual.m[row][column] - expected.m[row][column]) > 0.00001f) return false;
    return true;
}

std::shared_ptr<const AnimationClip> MakeClip(float start, float end)
{
    AnimationClip clip;
    clip.Duration = 4.0;
    clip.TicksPerSecond = 1.0;
    AnimationChannel channel;
    channel.NodeIndex = 0;
    channel.Positions = {{0.0, {start, 0, 0}}, {4.0, {end, 0, 0}}};
    clip.Channels.push_back(channel);
    return std::make_shared<const AnimationClip>(std::move(clip));
}

int main()
{
    Skeleton skeleton;
    skeleton.Nodes.push_back({"root", -1, Matrix::Identity, Matrix::Identity});
    skeleton.Bones.push_back({"root", 0, Matrix::Identity});
    Animator animator, independent;
    if (!animator.Initialize(skeleton) || !independent.Initialize(skeleton)) return 1;
    const auto moving = MakeClip(0, 4);
    const auto fixed = MakeClip(10, 10);
    animator.Play(moving);
    independent.Play(moving);
    animator.BlendTo(fixed, 2.0f, false);
    if (!animator.IsBlending() || animator.GetBlendProgress() != 0.0f ||
        !Near(animator.GetBoneMatrices()[0], Matrix::Identity)) return 2;
    animator.Update(1.0f);
    if (!Near(animator.GetBoneMatrices()[0], Matrix::CreateTranslation(5.5f, 0, 0)) ||
        animator.GetBlendProgress() != 0.5f || independent.GetTime() != 0.0) return 3;
    const Matrix beforeInterrupt = animator.GetBoneMatrices()[0];
    animator.BlendTo(MakeClip(20, 20), 1.0f, false);
    if (!Near(animator.GetBoneMatrices()[0], beforeInterrupt)) return 4;
    animator.Update(0.5f);
    if (!Near(animator.GetBoneMatrices()[0], Matrix::CreateTranslation(12.75f, 0, 0))) return 5;
    animator.Update(0.5f);
    if (animator.IsBlending() || !Near(animator.GetBoneMatrices()[0], Matrix::CreateTranslation(20, 0, 0))) return 6;
    animator.Update(10.0f);
    if (!animator.IsPlaybackFinished() || animator.GetNormalizedTime() != 1.0f) return 7;
    animator.BlendTo(moving, 0.0f);
    if (animator.IsBlending() || animator.GetTime() != 0.0) return 8;
    animator.Update(5.0f);
    if (animator.GetTime() != 1.0 || animator.IsPlaybackFinished()) return 9;
    const Matrix beforeInvalidDelta = animator.GetBoneMatrices()[0];
    animator.Update(-1.0f);
    animator.Update(std::numeric_limits<float>::quiet_NaN());
    if (!Near(animator.GetBoneMatrices()[0], beforeInvalidDelta)) return 10;
    animator.BlendTo(fixed, 10.0f, false);
    animator.Update(5.0f);
    if (animator.IsPlaybackFinished() || !animator.IsBlending()) return 11;
    animator.Update(5.0f);
    if (!animator.IsPlaybackFinished()) return 12;

    AnimationClip rotated = *fixed;
    const Quaternion targetRotation = Quaternion::CreateFromYawPitchRoll(0.8f, 0.4f, -0.6f);
    rotated.Channels[0].Rotations = {{0.0, targetRotation}};
    rotated.Channels[0].Scales = {{0.0, {3, 3, 3}}};
    animator.Play(MakeClip(0, 0));
    animator.BlendTo(std::make_shared<const AnimationClip>(rotated), 2.0f);
    animator.Update(1.0f);
    Quaternion halfway = Quaternion::Slerp(Quaternion::Identity, targetRotation, 0.5f);
    halfway.Normalize();
    const Matrix expected = Matrix::CreateScale(2.0f) * Matrix::CreateFromQuaternion(halfway) *
                            Matrix::CreateTranslation(5.0f, 0, 0);
    if (!Near(animator.GetBoneMatrices()[0], expected)) return 13;
    std::cout << "PASS: animated blend source, interruption continuity, exact target, loop/end, independent state, invalid delta, rotation/scale.\n";
}
