#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SimpleMath.h>

#include "Collision/Collider.h"
#include "Graphics/Effects/TrailRenderer.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/ObjectBase.h"

class LucianDrone;
class Texture;

/// 子機の特殊射撃の光線一式。撃つ向きの固定、構える手の位置、壁で止まる光線、その判定の形と命中効果を持ち、
/// 引き絞りの間に集まる光、放った光線、消えた後の余韻を描く。半透明の物体として世界へ登録する。
/// いつ構えていつ放つか、冷却、体の向きは行動層（LucianAction_DroneBeam.cpp）が決める。
class LucianDroneBeam final : public ObjectBase
{
public:
    bool Initialize(const LucianDroneBeamSettings& settings, std::string& error);
    /// 描画が使う共用素材を先に読む。
    static bool PreloadResources(const LucianDroneBeamSettings& settings, const std::atomic_bool& cancelled, std::string& error);

    // ----- 構え -----

    /// 子機を構える左手の位置（ワールド座標）。放った後は更新せず、反動で体が動いても子機と光線をその場に残す。
    void SetHandPosition(const DirectX::SimpleMath::Vector3& position) { m_HandPosition = position; }
    const DirectX::SimpleMath::Vector3& GetHandPosition() const { return m_HandPosition; }
    /// 放った向き。放ってから構えを解くまで値を持つ。
    const std::optional<DirectX::SimpleMath::Vector3>& GetFiredDirection() const { return m_FiredDirection; }
    /// 構えていない間に呼び、固定した向きを捨てる。
    void ReleaseAim() { m_FiredDirection.reset(); }

    // ----- 射撃 -----

    /// 子機の今の向きに固定して撃つ。砲口が壁に埋まっていて撃てなければ false。settings は余韻が消えるまでの値として写す。
    bool Fire(const LucianDroneBeamSettings& settings, LucianDrone& drone);
    /// 子機を動かした後に毎フレーム呼び、引き絞りの光と光線を砲口に合わせる。落下などで構えが解けたら光線も止める。
    /// chargeSeconds は引き絞りの経過秒数と全体の秒数。構えていなければ空。
    void FollowDrone(const LucianDroneBeamSettings& settings, const LucianDrone& drone,
        const std::optional<std::pair<float, float>>& chargeSeconds);
    /// 引き絞りの光だけを消す。放った光線と余韻は残る。
    void ClearCharge() { m_IsCharging = false; }
    /// 引き絞りの光・光線・余韻をすべて消す。
    void Stop() { m_IsCharging = m_IsShotVisible = false; }
    /// 光線が出ているか。余韻は含まない。
    bool IsFiring() const { return m_IsShotVisible && m_ShotSeconds < m_Settings.Seconds; }
    /// 光線の攻撃判定の形。光線が出ていなければ空。
    std::optional<BoundingCapsule> GetAttackCapsule(float radius) const;
    /// 敵に当たった位置へ命中効果を出す。direction は光線の進む向き。
    void EmitHitEffect(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& direction);

    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }
    DirectX::SimpleMath::Vector3 GetRenderSortPosition() const override
    { return m_IsCharging ? m_MuzzlePosition : (m_StartPoint + m_EndPoint) * 0.5f; }

private:
    // 光線の両端を今の砲口から決める。壁で止まったら true。
    bool UpdateLine(const LucianDrone& drone);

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
    std::optional<DirectX::SimpleMath::Vector3> m_FiredDirection;
    DirectX::SimpleMath::Vector3 m_HandPosition{};
    std::unique_ptr<ParticleEffect> m_HitEffect;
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
