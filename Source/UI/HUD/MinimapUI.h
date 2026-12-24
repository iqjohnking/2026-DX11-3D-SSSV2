#pragma once

#include <string>

#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "UI/Elements/SpriteUI.h"
#include "UI/HUD/GameUISettings.h"

class Camera;
class Renderer;

/// 小地図の一回の描画に使う値。位置と向きはワールドの XZ で、Vector2 の y はワールドの Z。
struct MinimapUIState
{
    /// 真上から見た画像の借用。R は歩ける床、G は壁、B は砂地で、上端が +Z 側。
    ID3D11ShaderResourceView* Map = nullptr;
    DirectX::SimpleMath::Vector2 MapMin;
    DirectX::SimpleMath::Vector2 MapSize;
    DirectX::SimpleMath::Vector2 PlayerPosition;
    /// 主役の正面と、視野の扇を向ける方向。どちらも長さ 1。
    DirectX::SimpleMath::Vector2 PlayerForward;
    DirectX::SimpleMath::Vector2 ViewForward;
};

/// 画面の右下に出す小地図。北（+Z）を上に固定し、主役を中央に置いて地図を流す。
class MinimapUI final
{
public:
    bool Initialize(const MinimapUISettings& settings, std::string& error);
    /// 中央から枠までに映る実際の距離（メートル）。
    float GetWorldRadius() const { return m_Settings.WorldRadius; }
    /// 扇の開きは camera の水平視野角と同じにする。
    void Draw(Renderer& renderer, const Camera& camera, const MinimapUIState& state, float scale);

private:
    MinimapUISettings m_Settings;
    SpriteUI m_Quad;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Buffer;
};
