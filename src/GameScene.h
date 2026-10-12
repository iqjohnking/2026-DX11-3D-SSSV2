#pragma once

#include "SceneBase.h"
#include "GameplayCameraController.h"
#include "FreeCameraController.h"

// ゲーム本編。地形を配置し、所有権をこの場面の物件コレクションへ渡す。
class GameScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::GAME; }
    bool Initialize(std::string& error) override;
    void Update(float deltaTime) override;
    bool UsesMouseLook() const override { return !m_FreeCameraMode; }

private:
    void SelectCameraController();
    std::uint64_t m_PlayerId = 0;
    bool m_FreeCameraMode = false;
    // 制御を切り替えても、この場面で調整した設定を保持する。
    GameplayCameraControllerSettings m_GameplayCameraSettings{};
    CameraArmSettings m_CameraArmSettings{};
    FreeCameraControllerSettings m_FreeCameraSettings{};
};
