#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Stage/CutsceneSystem.h"

// 関卡に書いた手順を順に実行する演出。カメラを動かし、手順に従ってロックを開く。
// 何がロックを開いた時に動くか（扉など）は知らない。
class StageCutscene final : public CutsceneBase
{
public:
    // unlock は Unlock 手順でロックを開く窓口。呼び出し側（ステージ）がロックと聞き手を持つ。
    StageCutscene(StageCutsceneDefinition definition, std::function<void(const std::string&)> unlock);
    const StageCutsceneDefinition& GetDefinition() const { return m_Definition; }
    bool Begin() override;
    bool Update(float realDeltaTime) override;
    void End() override;
    bool CanSkip() const override { return m_Definition.IsSkippable; }
    // 残りの Unlock 手順だけを実行し、見終えた時と同じロックを開いた状態にする。カメラは End で戻る。
    void Skip() override;

private:
    // 次の手順へ進み、カメラの移り始めの位置を今の表示から取る。
    void Advance();

    StageCutsceneDefinition m_Definition;
    std::function<void(const std::string&)> m_Unlock;
    std::size_t m_StepIndex = 0;
    float m_StepElapsed = 0.0f;
    DirectX::SimpleMath::Vector3 m_FromPosition{};
    DirectX::SimpleMath::Vector3 m_FromTarget{};
    // 演出前の遊び用カメラ。CameraBack はここへ戻る。
    DirectX::SimpleMath::Vector3 m_GameplayPosition{};
    DirectX::SimpleMath::Vector3 m_GameplayTarget{};
};
