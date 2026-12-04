#pragma once

#include <memory>
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "Graphics/Passes/FullscreenPass.h"

class Renderer;
class Texture;

// 地面へ投影する円形の画像。後処理後の WorldOverlay で、画面の深度から地形の形を読んで貼る。
// 描画するのは ObjectBase::Draw の中で、Game や Renderer を受け取れないため共用 Manager にする。
// 初期化は Renderer の後、終了は Renderer の前に Game が行う。
class GroundDecalPass final
{
public:
    struct Decal
    {
        DirectX::SimpleMath::Vector3 Center;
        float Radius = 1.0f;
        // 中心からこの高さの範囲（上下）にある面だけへ貼る。
        float HalfHeight = 1.0f;
        DirectX::SimpleMath::Vector2 UvPosition{0.0f, 0.0f};
        DirectX::SimpleMath::Vector2 UvSize{1.0f, 1.0f};
        // RGB はリニア値、Alpha は不透明度。
        DirectX::SimpleMath::Color Color{1.0f, 1.0f, 1.0f, 1.0f};
    };

    static std::shared_ptr<GroundDecalPass> GetInstance();
    GroundDecalPass(const GroundDecalPass&) = delete;
    GroundDecalPass& operator=(const GroundDecalPass&) = delete;
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    // 描画後は画面と深度を結び直し、WorldOverlay の状態（深度読み取り・Alpha 混色）へ戻す。
    HRESULT Draw(Renderer& renderer, const Texture& texture, const Decal& decal);

private:
    GroundDecalPass() = default;
    FullscreenPass m_Pass;
    // 深度は比べず、地形が書いた stencil の画素だけを通す。Initialize が成功した間だけ持つ。
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_ReceiverTest;
};
