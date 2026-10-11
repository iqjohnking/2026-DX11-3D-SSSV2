#include <d3d11.h>
#include <wrl/client.h>
#include <SimpleMath.h>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include "LucianAnimationController.h"
#include "ResourceManager.h"
#include "SkinnedModel.h"
#include "TextRenderer.h"
#define private public
#include "Renderer.h"
#undef private
// ウィンドウを作らず、実際の GPU 資源・キャッシュ・アニメーションを検査する。
#include "../src/Renderer.cpp"

using namespace DirectX::SimpleMath;
using State = LucianAnimationController::State;

bool Finite(const std::vector<Matrix>& matrices)
{
    for (const Matrix& matrix : matrices)
        for (const auto& row : matrix.m)
            for (float value : row)
                if (!std::isfinite(value)) return false;
    return true;
}

int main()
{
    const auto renderer = Renderer::GetInstance();
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, renderer->m_Device.GetAddressOf(), nullptr, renderer->m_Context.GetAddressOf()))) return 1;
    const auto resources = ResourceManager::GetInstance();
    const std::string modelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    std::string error;
    const auto model = resources->LoadSkinnedModel(modelPath, error);
    if (!model) { std::cerr << error << '\n'; return 2; }
    LucianAnimationController lucian, second;
    if (!lucian.Initialize(modelPath, model->GetSkeleton(), error) ||
        !second.Initialize(modelPath, model->GetSkeleton(), error))
    { std::cerr << error << '\n'; return 3; }
    if (lucian.GetState() != State::Idle || lucian.IsTransitioning()) return 4;
    for (std::size_t i = 0; i < LucianAnimationController::kStateCount; ++i)
    {
        const auto state = static_cast<State>(i);
        const auto clip = lucian.GetClip(state);
        if (!clip || clip != second.GetClip(state) || lucian.GetDurationSeconds(state) <= 0.0f) return 5;
        if (!lucian.PlayStateImmediately(state)) return 6;
        lucian.Update(lucian.GetDurationSeconds(state) * 0.5f);
        if (!Finite(lucian.GetBoneMatrices()) || std::abs(lucian.GetNormalizedTime() - 0.5f) > 0.0001f) return 7;
        const float progress = lucian.GetNormalizedTime();
        if (!lucian.TransitionTo(state) || lucian.GetNormalizedTime() != progress) return 8;
        lucian.Update(lucian.GetDurationSeconds(state) * 2.0f);
        if (lucian.HasFinished() == lucian.GetLooping(state)) return 9;
        std::cout << lucian.GetStateName(state) << ": seconds=" << lucian.GetDurationSeconds(state)
                  << " loop=" << lucian.GetLooping(state) << " speed=" << lucian.GetPlaybackSpeed(state) << '\n';
    }
    if (second.GetState() != State::Idle || second.GetNormalizedTime() != 0.0f) return 10;
    if (lucian.GetClip(State::Walk) != lucian.GetClip(State::Jog)) return 11;
    if (lucian.TransitionTo(State::Count) || lucian.PlayStateImmediately(static_cast<State>(999))) return 12;
    if (!lucian.PlayStateImmediately(State::Idle) || !lucian.TransitionTo(State::Run)) return 13;
    lucian.Update(0.075f);
    if (!lucian.IsTransitioning() || std::abs(lucian.GetTransitionProgress() - 0.5f) > 0.0001f) return 14;
    if (!lucian.TransitionTo(State::AttackA)) return 15;
    lucian.Update(0.15f);
    if (lucian.IsTransitioning() || lucian.GetState() != State::AttackA || !Finite(lucian.GetBoneMatrices())) return 16;
    lucian.Update(lucian.GetDurationSeconds(State::AttackA));
    if (!lucian.HasFinished()) return 17;
    if (!lucian.PlayStateImmediately(State::AttackA) || lucian.GetNormalizedTime() != 0.0f) return 18;
    const State beforeFailure = lucian.GetState();
    if (lucian.Initialize("assets/model/missing-model.fbx", model->GetSkeleton(), error) ||
        error.empty() || lucian.GetState() != beforeFailure || !lucian.HasState(State::Idle)) return 19;
    resources->Shutdown();
    std::cout << "PASS: packaged 16 states, shared immutable clips, independent playback, loop/end, no repeated restart, transition/interruption, invalid state and load failure.\n";
    renderer->Shutdown();
}
