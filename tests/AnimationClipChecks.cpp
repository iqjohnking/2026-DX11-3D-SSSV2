#include <cmath>
#include <iostream>
#include <memory>
#include <type_traits>
#include "AnimationClip.h"
#include "Animator.h"
#include "ResourceManager.h"
#include "Shader.h"
#include "SkinningPalette.h"

using namespace DirectX::SimpleMath;

static_assert(std::is_same_v<decltype(std::declval<ResourceManager&>().LoadTexture("", std::declval<std::string&>())), std::shared_ptr<const Texture>>);
static_assert(std::is_same_v<decltype(std::declval<ResourceManager&>().LoadShader("", "", std::declval<std::string&>())), std::shared_ptr<const Shader>>);
static_assert(requires(const Texture& texture, const Shader& shader, const SkinningPalette& palette,
                       const std::vector<Matrix>& matrices) {
    texture.SetGpu();
    shader.SetGpu();
    palette.Bind(matrices);
});

bool Near(const Matrix& actual, const Matrix& expected)
{
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            if (!std::isfinite(actual.m[row][column]) ||
                std::abs(actual.m[row][column] - expected.m[row][column]) > 0.00001f) return false;
    return true;
}

int main()
{
    const Matrix rotation = Matrix::CreateFromQuaternion(Quaternion::CreateFromYawPitchRoll(0.7f, -0.4f, 0.2f));
    const Matrix scale = Matrix::CreateScale(2.0f, 3.0f, 4.0f);
    const Matrix fallback = scale * rotation * Matrix::CreateTranslation(1.0f, 2.0f, 3.0f);
    AnimationClip clip;
    clip.Duration = 2.0;
    clip.TicksPerSecond = 1.0;
    AnimationChannel channel;
    channel.NodeIndex = 0;
    channel.Positions = {{0.0, {4.0f, 5.0f, 6.0f}}, {1.0, {8.0f, 9.0f, 10.0f}}};
    clip.Channels.push_back(channel);
    std::vector<Matrix> locals;
    clip.SampleLocalMatrices(0.5, {fallback, fallback}, locals);
    const Matrix positionExpected = scale * rotation * Matrix::CreateTranslation(6.0f, 7.0f, 8.0f);
    if (!Near(locals[0], positionExpected))
    {
        std::cerr << "FAIL: position-only channel must retain bind rotation and scale.\n";
        return 1;
    }
    if (!Near(locals[1], fallback)) return 2;

    Skeleton skeleton;
    skeleton.Nodes.push_back({"root", -1, fallback, fallback});
    skeleton.Bones.push_back({"root", 0, Matrix::Identity});
    Animator animator;
    if (!animator.Initialize(skeleton)) return 3;
    if (animator.GetBoneMatrices().size() != SkinningConstants::kMaxBones) return 7;
    Skeleton tooManyBones = skeleton;
    tooManyBones.Bones.resize(SkinningConstants::kMaxBones + 1, skeleton.Bones[0]);
    Animator oversized;
    if (oversized.Initialize(tooManyBones)) return 8;
    animator.Play(std::make_shared<const AnimationClip>(clip));
    animator.Update(0.5f);
    if (!Near(animator.GetBoneMatrices()[0], positionExpected)) return 4;

    clip.Channels[0].Positions.clear();
    clip.Channels[0].Scales = {{0.0, {5.0f, 6.0f, 7.0f}}};
    clip.SampleLocalMatrices(0.5, {fallback}, locals);
    if (!Near(locals[0], Matrix::CreateScale(5.0f, 6.0f, 7.0f) * rotation *
              Matrix::CreateTranslation(1.0f, 2.0f, 3.0f))) return 5;

    clip.Channels[0].Scales.clear();
    const Quaternion authoredRotation = Quaternion::CreateFromYawPitchRoll(-0.2f, 0.5f, -0.8f);
    clip.Channels[0].Rotations = {{0.0, authoredRotation}};
    clip.SampleLocalMatrices(0.5, {fallback}, locals);
    if (!Near(locals[0], scale * Matrix::CreateFromQuaternion(authoredRotation) *
              Matrix::CreateTranslation(1.0f, 2.0f, 3.0f))) return 6;

    std::cout << "PASS: missing rotation keys, untouched nodes, Animator pose, scale-only and authored rotation.\n";
    return 0;
}
