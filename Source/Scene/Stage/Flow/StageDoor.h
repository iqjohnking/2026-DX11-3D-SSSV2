#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include "Graphics/Particles/ParticleEmitter.h"
#include "Object/Transform.h"
#include "Scene/Definition/SceneDefinition.h"

class ObjectBase;

// 聞いているロックが開くと、揺れながら沈んで煙を出す。カメラには触れず、遊び中も演出中も実時間で動く。
class StageDoor final
{
public:
    static bool PreloadResources(const StageDoorDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(const StageDoorDefinition& definition, std::string& error);
    const StageDoorDefinition& GetDefinition() const { return m_Definition; }
    // 閉じた位置を覚えて沈み始める。扉が見つからなければ何もしない。
    void Open(std::weak_ptr<ObjectBase> door);
    void Update(float realDeltaTime);
    // 沈み切った位置へ置き、煙を消す。演出を飛ばした時に使う。
    void Finish();
    bool IsOpening() const { return m_IsOpening; }

private:
    void Place(float progress, float openTime) const;

    StageDoorDefinition m_Definition;
    std::vector<std::unique_ptr<ParticleEmitter>> m_SmokeEmitters;
    std::weak_ptr<ObjectBase> m_Door;
    Transform m_ClosedTransform;
    float m_Elapsed = 0.0f;
    bool m_IsOpening = false;
};
