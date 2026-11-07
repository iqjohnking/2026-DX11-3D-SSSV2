#pragma once

#include "Graphics/Material/ModelAppearance.h"

#include <memory>
#include <string>

class Shader;
class StaticModel;

#include "Camera/CameraInteractionState.h"
#include "Object/ObjectBase.h"

// モデルの読み込みと描画を確認する具体的な場面オブジェクト。
class TestModelObj final : public ObjectBase
{
public:
    // 確認用なので、近距離フェードだけを使う。
    TestModelObj() : m_CameraInteraction(CameraInteractionSettings{false, false, true, false}) {}
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    // 指定されたモデルと、場面共通の静的 Toon Shader を読み込む。
    bool Initialize(const std::string& modelPath, std::string& error);
    void Draw() override;
    void DrawShadow() override;
private:
    CameraInteractionState m_CameraInteraction;
    ModelAppearance m_Appearance;
    // モデルと Shader は共用し、ObjectBase の Transform はオブジェクトごとに保持する。
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const StaticModel> m_Model;
};
