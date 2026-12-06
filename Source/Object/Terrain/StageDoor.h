#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include "Graphics/Particles/ParticleEffect.h"
#include "Object/Terrain/StagePlatform.h"
#include "Scene/Definition/SceneDefinition.h"

// 箱形の見た目と衝突を使い、開くと自分の位置を動かす。
class StageDoor final : public StagePlatform
{
public:
    using StagePlatform::StagePlatform;

    static bool PreloadResources(const SceneObjectDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    bool InitializeDoor(const SceneObjectDefinition& definition, std::string& error);
    void Open();
    void UpdateOpening(float deltaTime);
    void FinishOpening();
    bool IsOpen() const { return m_State == State::Open; }
    bool HasStartedOpening() const { return m_State != State::Closed; }
#if defined(_DEBUG)
    void SetClosedTransform(const Transform& transform);
#endif

private:
    enum class State { Closed, Opening, Open };
    void Place(float progress);

    StageDoorDefinition m_Definition;
    std::vector<std::unique_ptr<ParticleEffect>> m_SmokeEffects;
    Transform m_ClosedTransform;
    float m_Elapsed = 0.0f;
    State m_State = State::Closed;
};
