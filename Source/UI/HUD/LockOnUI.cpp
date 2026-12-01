#include "UI/HUD/LockOnUI.h"

#include <algorithm>
#include <cmath>

#if defined(_DEBUG)
#include "Resource/ResourceManager.h"
#endif
#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"

using namespace DirectX::SimpleMath;

bool LockOnUI::Initialize(const LockOnUISettings& settings, std::string& error)
{
    if (!m_Frame.Initialize(settings.Texture, error)) return false;
    if (!m_Frame.SetPivot({0.5f, 0.5f}))
    {
        error = "Invalid lock-on UI pivot.";
        return false;
    }
    m_Settings = settings;
    m_ElapsedSeconds = 0.0f;
    m_TargetId = 0;
    return true;
}

#if defined(_DEBUG)
bool LockOnUI::ApplyEditorSettings(const LockOnUISettings& settings, std::string& error)
{
    if (settings.Texture != m_Settings.Texture)
    {
        const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
        if (!resources)
        {
            error = "ResourceManager is unavailable.";
            return false;
        }
        const std::shared_ptr<const Texture> texture = resources->LoadTexture(settings.Texture, error);
        if (!texture) return false;
        m_Frame.SetTexture(texture);
    }
    m_Settings = settings;
    return true;
}
#endif

void LockOnUI::Update(float deltaTime, std::uint64_t targetId)
{
    // 新規ロックと対象変更のときだけ、小さい候補表示から再生する。
    if (targetId != m_TargetId)
    {
        m_TargetId = targetId;
        m_ElapsedSeconds = 0.0f;
    }
    if (m_TargetId != 0 && std::isfinite(deltaTime) && deltaTime > 0.0f)
    {
        m_ElapsedSeconds = std::min(m_ElapsedSeconds + deltaTime, m_Settings.AnimationSeconds);
    }
}

void LockOnUI::Draw(Renderer& renderer, const Camera& camera, const std::optional<Vector3>& targetPosition,
    std::uint64_t targetId, const std::optional<Vector3>& candidatePosition, float scale)
{
    // ロック中は対象を、未ロックなら押した時に選ばれる候補を表示する。
    const bool isLocked = targetPosition.has_value();
    const std::optional<Vector3>& position = isLocked ? targetPosition : candidatePosition;
    if (!position.has_value()) return;

    // Update より後にロックした当フレームは、まだ対象を受け取っていないため候補表示から始める。
    float progress = 0.0f;
    if (isLocked && targetId == m_TargetId)
    {
        progress = std::clamp(m_ElapsedSeconds / m_Settings.AnimationSeconds, 0.0f, 1.0f);
    }
    DrawFrame(renderer, camera, *position, progress, scale);
}

void LockOnUI::DrawFrame(Renderer& renderer, const Camera& camera, const Vector3& position, float progress, float scale)
{
    const std::optional<Vector2> screen = camera.ProjectToScreen(position, static_cast<float>(renderer.GetWidth()), static_cast<float>(renderer.GetHeight()));
    // TODO: 画面外の候補を画面端に表示するか、表示方法を決める。
    if (!screen) return;

    const float size = (m_Settings.StartSize + (m_Settings.LockedSize - m_Settings.StartSize) * progress) * scale;
    const Color color = Color::Lerp(m_Settings.StartColor, m_Settings.LockedColor, progress);
    if (!m_Frame.SetSize({size, size}) || !m_Frame.SetColor(ColorSpace::SrgbToLinear(color))) return;

    m_Frame.GetTransform().SetPosition({screen->x, screen->y, 0.0f});
    m_Frame.GetTransform().SetRotation({0.0f, 0.0f, DirectX::XMConvertToRadians(m_Settings.RotationDegrees * progress)});
    m_Frame.Draw();
}
