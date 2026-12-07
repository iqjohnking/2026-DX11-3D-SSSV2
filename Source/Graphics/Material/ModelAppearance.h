#pragma once

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>
#include "Graphics/Material/InstanceOverride.h"
#include "Graphics/Material/OutlineSettings.h"

class Texture;

/// モデルを描くオブジェクトだけが持つ CPU 外観データ。読み込みや GPU 資源の作成は担当しない。
class ModelAppearance final
{
public:
    InstanceOverride Parameters; // Tint と Flash。GPU へ渡す 32 バイトの色パラメーター。
    OutlineSettings Outline;

    /// ponytail: 材質番号で画像だけを選ぶ。nullptr はモデルの既定画像へ戻す。
    void SetTextureOverride(std::size_t materialIndex, std::shared_ptr<const Texture> texture)
    {
        if (texture && materialIndex >= m_TextureOverrides.size())
        {
            m_TextureOverrides.resize(materialIndex + 1);
        }
        if (materialIndex < m_TextureOverrides.size())
        {
            m_TextureOverrides[materialIndex] = std::move(texture);
        }
    }
    const std::vector<std::shared_ptr<const Texture>>& GetTextureOverrides() const { return m_TextureOverrides; }

private:
    std::vector<std::shared_ptr<const Texture>> m_TextureOverrides;
};
