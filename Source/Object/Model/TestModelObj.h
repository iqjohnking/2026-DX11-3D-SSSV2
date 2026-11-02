#pragma once

#include "Graphics/Material/ModelAppearance.h"

#include <memory>
#include <string>

class Shader;
class StaticModel;

#include "Object/ObjectBase.h"

// モデルの読み込みと描画を確認する具体的な場面オブジェクト。
class TestModelObj final : public ObjectBase
{
public:
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    // 指定されたモデルと、場面共通の静的 Toon Shader を読み込む。
    bool Initialize(const std::string& modelPath, std::string& error);
    void Draw() override;
    void DrawShadow() override;
private:
    ModelAppearance m_Appearance;
    // モデルと Shader は共用し、ObjectBase の Transform はオブジェクトごとに保持する。
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const StaticModel> m_Model;
};
