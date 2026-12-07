#pragma once

#include <cstdint>
#include <optional>
#include "UI/HUD/GameUISettings.h"
#include "UI/Elements/SpriteUI.h"

class Camera;
class Renderer;

/// ロック中の対象か未ロック時の候補を画面へ投影して枠を描く。枠の大きさは画面用の設定と演出の進み具合で決まる。
class LockOnUI final
{
public:
    bool Initialize(const LockOnUISettings& settings, std::string& error);
#if defined(_DEBUG)
    bool ApplyEditorSettings(const LockOnUISettings& settings, std::string& error);
#endif
    /// ロック対象の変化を受け取り、ロック演出の経過時間を進める。0 は未ロック。
    void Update(float deltaTime, std::uint64_t targetId);
    void Draw(Renderer& renderer, const Camera& camera, const std::optional<DirectX::SimpleMath::Vector3>& targetPosition,
        std::uint64_t targetId, const std::optional<DirectX::SimpleMath::Vector3>& candidatePosition, float scale);

    void DrawFrame(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float progress, float scale);

private:
    LockOnUISettings m_Settings;
    SpriteUI m_Frame;
    float m_ElapsedSeconds = 0.0f;
    // Update で受け取った対象。演出の経過時間はこの対象のもの。
    std::uint64_t m_TargetId = 0;
};
