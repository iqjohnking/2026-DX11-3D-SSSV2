#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <SimpleMath.h>

#include "Graphics/Effects/TrailRenderer.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailSettings.h"
#include "Object/ObjectBase.h"

class Texture;

/// 本体や分身の剣が記録した刀根と切っ先の軌跡を、三角帯として描く。
/// 点の追加は LucianSword が行い、年齢と消去・描画はこのオブジェクトが行う。
class LucianSwordTrail final : public ObjectBase
{
public:
    /// 同時に残す軌跡の上限。上限に達したら最も古く始まった軌跡を捨てる。
    static constexpr std::size_t kMaxSegments = 32;
    /// 共用素材だけを先に読み、オブジェクトは作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    LucianSwordTrail() = default;
    bool Initialize(const LucianSwordTrailStyleSet& styles, std::string& error);
    /// 刀身の長さのうち、軌跡を引く刀根の位置の割合。styleName は sword_trails.json の styles の名前。
    float GetBladeStartRatio(std::string_view styleName) const;
    /// ワールド座標の刀根と切っ先を記録する。同じ streamId の軌跡が閉じたか、種類が変わったか、切っ先が設定距離を超えて離れた場合は別の軌跡を始める。
    /// swingSeconds は振り始めからの時間。種類ごとの引き始めの時間に達するまでは記録しない。
    /// isFollowingBody は始めた時に決まり、その軌跡は消えるまで MoveFollowingSegments で動く。
    void AddSample(std::string_view styleName, float swingSeconds, const DirectX::SimpleMath::Vector3& root, const DirectX::SimpleMath::Vector3& tip,
        std::uint64_t streamId = 0, bool isFollowingBody = false);
    /// 本体に付いて動く軌跡を、本体が進んだ分（ワールド座標）だけ平行移動する。向きの変化には付いていかない。
    void MoveFollowingSegments(const DirectX::SimpleMath::Vector3& displacement);
    /// streamId の軌跡への追記を止める。記録済みの点は描画を続け、次のサンプルから新しい軌跡を始める。
    void EndSegment(std::uint64_t streamId = 0);
    void Update(float deltaTime) override;
    void Draw() override;
    /// 屈折を使う描画可能な帯があれば true。半透明描画の前に背景をコピーするかの判断に使う。
    bool HasRefractiveSegments() const;
#if defined(_DEBUG)
    /// 編集や保存に使う現在の軌跡設定を返す。
    const LucianSwordTrailStyleSet& GetStyles() const { return m_Styles; }
    /// 各スタイルの屈折の強さと明るさだけを描画に反映する。
    void SetRefractionSettings(const LucianSwordTrailStyleSet& styles);
#endif
    DirectX::SimpleMath::Vector3 GetRenderSortPosition() const override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }

private:
    DirectX::SimpleMath::Vector3 m_LastLocalTip{};
    struct Sample
    {
        DirectX::SimpleMath::Vector3 Root;
        DirectX::SimpleMath::Vector3 Tip;
        float AgeSeconds = 0.0f;
    };
    // 一本の軌跡。作った時の種類の見た目を、消えるまで使い続ける。
    struct Segment
    {
        std::size_t StyleIndex = 0;
        std::uint64_t StreamId = 0;
        bool IsOpen = true;
        bool IsFollowingBody = false;
        std::vector<Sample> Samples;
    };

    void StartSegment(std::size_t styleIndex, std::uint64_t streamId, bool isFollowingBody);
    // 一本分の頂点を scratch の末尾へ追加し、追加した頂点数を返す。
    std::size_t BuildVertices(const Segment& segment, std::vector<Vertex3D>& outVertices) const;

    LucianSwordTrailStyleSet m_Styles{};
    // m_Styles.Styles と同じ並び。
    std::vector<std::shared_ptr<const Texture>> m_Textures;
    TrailRenderer m_Renderer;
    std::vector<Segment> m_Segments;
    std::vector<Vertex3D> m_ScratchVertices;
};
