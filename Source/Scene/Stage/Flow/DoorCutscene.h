#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "Graphics/Particles/ParticleEmitter.h"
#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Stage/CutsceneSystem.h"

class ObjectBase;

// 扉の移動、煙、専用カメラを再生する。開始条件はステージが判定する。
class DoorCutscene final : public CutsceneBase
{
public:
    static bool PreloadResources(const std::optional<DoorCutsceneSettings>& settings,
        const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(const std::optional<DoorCutsceneSettings>& settings, std::string& error);
    void SetDoor(std::weak_ptr<ObjectBase> door);
    bool Begin() override;
    bool Update(float realDeltaTime) override;
    void End() override;
    bool CanSkip() const override;
    void Skip() override;

private:
    std::optional<DoorCutsceneSettings> m_Settings;
    std::vector<std::unique_ptr<ParticleEmitter>> m_SmokeEmitters;
    std::weak_ptr<ObjectBase> m_Door;
    Transform m_ClosedDoorTransform;
    DirectX::SimpleMath::Vector3 m_StartCameraPosition{};
    DirectX::SimpleMath::Vector3 m_StartCameraTarget{};
    float m_Elapsed = 0.0f;
};
