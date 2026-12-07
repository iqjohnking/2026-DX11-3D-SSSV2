#pragma once

#include "Object/Sprite/SpriteBase.h"

/// カメラの位置へ正面を向ける画像。Size と Position はワールド単位。
class SpriteBillboard final : public SpriteBase
{
public:
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }
    /// 向きはカメラから計算し、Transform の Z 回転だけを画像のロールに使用する。
    void Draw() override;
    /// 指定された行列で描く。サイズにはワールド姿勢の X・Y の拡縮を、ロールには Z 回転を使う。
    void DrawInFrame(const DirectX::SimpleMath::Matrix& frame);

private:
    // 粒子用 PS はテクスチャと頂点色の乗算だけなので、HDR へ描く Billboard でも共用する。
    const char* GetDefaultPixelShaderPath() const override { return "shader/ParticlePS.cso"; }
};
