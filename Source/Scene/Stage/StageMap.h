#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "Scene/Definition/SceneDefinition.h"

class Shader;
class StageDoor;

/// 小地図の元になる、真上から見た区域ごとの画像。関卡の開始時に当たり判定の形から一度だけ描き、遊んでいる間は使い回す。
class StageMap final
{
public:
    /// 画素の R は歩ける床、G は壁と建物、B は砂地。どれも 0 か 1。
    struct Image
    {
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> Target;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> View;
        /// 画像が覆うワールドの XZ の範囲。Vector2 の y はワールドの Z で、画像の上端が +Z 側。
        DirectX::SimpleMath::Vector2 Min;
        DirectX::SimpleMath::Vector2 Size;
        StageMinimapSettings Settings;
    };

    /// 全ての画像を描く。地形の配置が済んでから呼ぶ。小地図の設定がない関卡では何も作らずに true を返す。
    /// margin は区域の端に立ったときに小地図へ映る、区域の外の幅（メートル）。
    bool Build(const SceneDefinition& definition, float margin, std::string& error);
    /// 開き切ったか閉じ切った扉があれば、その扉が映る画像の、扉の部分だけを一度描き直す。
    void Update();
    /// area の画像。area が nullptr か、専用の設定がなければステージ全体の画像。小地図のない関卡では nullptr。
    const Image* FindImage(const StageAreaDefinition* area) const;

private:
    bool CreateImage(const DirectX::SimpleMath::Vector2& min, const DirectX::SimpleMath::Vector2& max,
        const StageMinimapSettings& settings, Image& outImage, std::string& error) const;
    /// 画像のうち、ワールドの XZ で min から max までの部分だけを描き直す。
    bool DrawImage(const Image& image, const DirectX::SimpleMath::Vector2& min, const DirectX::SimpleMath::Vector2& max, std::string& error) const;

    struct DrawnDoor
    {
        std::weak_ptr<const StageDoor> Door;
        // 画像に描いてある状態。扉の状態と違えば描き直す。
        bool IsOpen = false;
    };
    std::shared_ptr<const Shader> m_Shader;
    // 鍵は Area の Id。
    std::map<std::string, Image> m_AreaImages;
    Image m_StageImage;
    std::vector<DrawnDoor> m_Doors;
};
