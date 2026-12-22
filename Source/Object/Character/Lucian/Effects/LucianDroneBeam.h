#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <SimpleMath.h>

#include "Graphics/Effects/TrailRenderer.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/ObjectBase.h"

class Texture;

/// 子機の特殊射撃の光。引き絞りの間に集まる光、放った光線、消えた後の余韻を描く。
/// 攻撃判定・壁との交差・引き絞りの進みは持ち主が決める。
class LucianDroneBeam final : public ObjectBase
{
public:
    bool Initialize(std::string& error);
    /// 描画が使う共用素材を先に読む。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);

    /// 引き絞りの光を、渡した経過秒数の姿にする。構えている間は毎フレーム呼び、終わったら ClearCharge で消す。
    void SetCharge(const LucianDroneBeamSettings& settings, const DirectX::SimpleMath::Vector3& dronePosition,
        const DirectX::SimpleMath::Vector3& muzzlePosition, float elapsedSeconds, float totalSeconds);
    void ClearCharge() { m_IsCharging = false; }
    /// 光線を出し始める。settings は余韻が消えるまでの値として写す。
    void Fire(const LucianDroneBeamSettings& settings);
    /// 光線の両端をワールド座標で更新する。
    void SetLine(const DirectX::SimpleMath::Vector3& startPoint, const DirectX::SimpleMath::Vector3& endPoint)
    {
        m_StartPoint = startPoint;
        m_EndPoint = endPoint;
    }
    /// 引き絞りの光・光線・余韻をすべて消す。
    void Stop() { m_IsCharging = m_IsShotVisible = false; }
    /// 光線が出ているか。余韻は含まない。
    bool IsFiring() const { return m_IsShotVisible && m_ShotSeconds < m_Settings.Seconds; }
    const DirectX::SimpleMath::Vector3& GetStartPoint() const { return m_StartPoint; }
    const DirectX::SimpleMath::Vector3& GetEndPoint() const { return m_EndPoint; }

    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }
    DirectX::SimpleMath::Vector3 GetRenderSortPosition() const override
    { return m_IsCharging ? m_MuzzlePosition : (m_StartPoint + m_EndPoint) * 0.5f; }

private:
    // 引き絞り：子機の上に開く三本の線、集まる光の筋、砲口の光の玉。
    void BuildMarks();
    void BuildGather();
    void BuildOrb();
    // 射撃：光線の本体、砲口の閃光、周りに巻く光の筋。
    void BuildBeam();
    void BuildMuzzleFlash();
    void BuildSpirals();

    // 頂点を足して一本の帯にする。
    void AddGlow(const DirectX::SimpleMath::Vector3& center, float radius, const DirectX::SimpleMath::Color& color);
    // 両端へ細く消えていく光の筋。
    void AddStreak(const DirectX::SimpleMath::Vector3& start, const DirectX::SimpleMath::Vector3& end, float radius,
        const DirectX::SimpleMath::Color& color);
    // 半径が流れに沿って波打つ光線。
    void AddBeamLayer(float radius, const DirectX::SimpleMath::Color& color);
    void AddEdgePair(const DirectX::SimpleMath::Vector3& center, const DirectX::SimpleMath::Vector3& side, float textureU,
        const DirectX::SimpleMath::Color& color);
    void EndStrip(std::size_t firstVertex);
    // 帯の面をカメラへ向ける幅の向き。
    DirectX::SimpleMath::Vector3 GetSide(const DirectX::SimpleMath::Vector3& center, const DirectX::SimpleMath::Vector3& direction) const;

    LucianDroneBeamSettings m_Settings{};
    std::shared_ptr<const Texture> m_Texture;
    TrailRenderer m_Renderer;
    // 描画のたびに作り直す。
    std::vector<Vertex3D> m_Vertices;
    std::vector<TrailDrawRange> m_Ranges;
    DirectX::SimpleMath::Vector3 m_CameraPosition{};
    DirectX::SimpleMath::Vector3 m_DronePosition{};
    DirectX::SimpleMath::Vector3 m_MuzzlePosition{};
    DirectX::SimpleMath::Vector3 m_StartPoint{};
    DirectX::SimpleMath::Vector3 m_EndPoint{};
    float m_ChargeSeconds = 0.0f;
    float m_ChargeTotalSeconds = 0.0f;
    float m_ShotSeconds = 0.0f;
    bool m_IsCharging = false;
    bool m_IsShotVisible = false;
};
