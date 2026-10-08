#pragma once

#include <memory>

#include "ObjectBase.h"
#include "Shader.h"
#include "StaticModel.h"

// モデルの読み込みと描画を確認する具体的な場面物件。
class TestModelObj final : public ObjectBase
{
public:
    // 指定されたモデルと、標準の静的モデル Shader を読み込む。
    bool Initialize(const std::string& modelPath, std::string& error);
    void Draw() override;
private:
    // モデルと Shader は共用し、ObjectBase の Transform は物件ごとに保持する。
    std::shared_ptr<Shader> m_Shader;
    std::shared_ptr<StaticModel> m_Model;
};
