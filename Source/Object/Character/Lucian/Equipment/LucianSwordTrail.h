#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>
#include <d3d11.h>
#include <wrl/client.h>
#include <SimpleMath.h>

#include "Collision/AttackSettings.h"
#include "Graphics/Model/Vertex3D.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailSettings.h"
#include "Object/ObjectBase.h"

class Shader;
class Texture;

// 剣の攻撃判定の窓が開いている間の刀根と切っ先の軌跡を、三角帯として描く。
// 点の追加は LucianSword が行い、年齢と消去・描画はこのオブジェクトが行う。
class LucianSwordTrail final : public ObjectBase
{
public:
    // 同時に残す軌跡の本数。頂点バッファの大きさを決めるため、古い一本から捨てる。
    static constexpr std::size_t kMaxSegments = 32;
    // 共用素材だけを先に読み、オブジェクトは作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    LucianSwordTrail() = default;
    bool Initialize(const LucianSwordTrailStyleSet& styles, std::string& error);
    // 刀身の長さのうち、軌跡を引く刀根の位置の割合は強度ごとの設定にある。
    float GetBladeStartRatio(HitStrength strength) const;
    // 窓が開いている一フレームのサンプリング。窓が開いた直後・強度の変更・瞬間移動の後は別の一本として始める。
    void AddSample(HitStrength strength, const DirectX::SimpleMath::Vector3& root, const DirectX::SimpleMath::Vector3& tip, std::uint64_t streamId = 0);
    // 窓が閉じた。記録済みの点は寿命まで残り、次の AddSample は新しい一本になる。
    void EndSegment(std::uint64_t streamId = 0);
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }

private:
    struct Sample
    {
        DirectX::SimpleMath::Vector3 Root;
        DirectX::SimpleMath::Vector3 Tip;
        float AgeSeconds = 0.0f;
    };
    // 一本の軌跡。作った時の強度の見た目を、消えるまで使い続ける。
    struct Segment
    {
        std::size_t StyleIndex = 0;
        std::uint64_t StreamId = 0;
        bool IsOpen = true;
        std::vector<Sample> Samples;
    };

    void StartSegment(std::size_t styleIndex, std::uint64_t streamId);
    // 一本分の頂点を scratch の末尾へ追加し、追加した頂点数を返す。
    std::size_t BuildVertices(const Segment& segment, std::vector<Vertex3D>& outVertices) const;

    LucianSwordTrailStyleSet m_Styles{};
    std::array<std::shared_ptr<const Texture>, LucianSwordTrailStyleSet::kStyleCount> m_Textures;
    std::shared_ptr<const Shader> m_Shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
    std::size_t m_VertexCapacity = 0;
    std::vector<Segment> m_Segments;
    std::vector<Vertex3D> m_ScratchVertices;
};
