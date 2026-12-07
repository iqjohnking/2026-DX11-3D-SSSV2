#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Stage/CutsceneSystem.h"

class StageDoor;

/// ステージで設定した手順を順に実行する演出。
class StageCutscene final : public CutsceneBase
{
public:
    StageCutscene(StageCutsceneDefinition definition, std::function<std::shared_ptr<StageDoor>(const std::string&)> findDoor);
    const StageCutsceneDefinition& GetDefinition() const { return m_Definition; }
    bool Begin() override;
    bool Update(float realDeltaTime) override;
    void End() override;
    bool CanSkip() const override { return m_Definition.IsSkippable; }
    /// この演出が開く扉だけを開き切った状態にする。カメラは End で戻る。
    void Skip() override;

private:
    // 次の手順へ進み、カメラの移り始めの位置を今の表示から取る。
    void Advance();

    StageCutsceneDefinition m_Definition;
    std::function<std::shared_ptr<StageDoor>(const std::string&)> m_FindDoor;
    std::size_t m_StepIndex = 0;
    float m_StepElapsed = 0.0f;
    DirectX::SimpleMath::Vector3 m_FromPosition{};
    DirectX::SimpleMath::Vector3 m_FromTarget{};
    // 演出前の遊び用カメラ。CameraBack はここへ戻る。
    DirectX::SimpleMath::Vector3 m_GameplayPosition{};
    DirectX::SimpleMath::Vector3 m_GameplayTarget{};
};
