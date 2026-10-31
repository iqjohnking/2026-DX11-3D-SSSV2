#include "UI/Loading/LoadingScreen.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"

#include "Resource/ResourceManager.h"

#include "UI/Elements/SpriteUI.h"

using namespace DirectX::SimpleMath;

LoadingScreen::LoadingScreen() = default;
LoadingScreen::~LoadingScreen() = default;

bool LoadingScreen::Initialize(const SceneFlowData& data, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    const std::shared_ptr<const Texture> texture = resources->LoadTexture(data.LoadingTexture, error, TextureSamplingMode::Raw);
    if (!texture) return false;

    const long long cellWidth = static_cast<long long>(data.FrameWidth) + 2LL * data.PaddingPixels;
    const long long cellHeight = static_cast<long long>(data.FrameHeight) + 2LL * data.PaddingPixels;
    if (data.Columns <= 0 || data.Rows <= 0 || cellWidth <= 0 || cellHeight <= 0 ||
        cellWidth > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION / data.Columns ||
        cellHeight > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION / data.Rows)
    {
        error = "assets/settings/scene_flow.json.loading: atlas dimensions exceed the texture limit.";
        return false;
    }
    const long long width = cellWidth * data.Columns;
    const long long height = cellHeight * data.Rows;
    if (texture->GetFormat() != DXGI_FORMAT_R8_UNORM || texture->GetWidth() != width || texture->GetHeight() != height)
    {
        error = "assets/settings/scene_flow.json.loading: atlas format or dimensions do not match.";
        return false;
    }
    std::unique_ptr<SpriteUI> sprite = std::make_unique<SpriteUI>();
    if (!sprite || !sprite->Initialize(texture, error, "shader/SpriteMaskPS.cso")) return false;

    if (!sprite->SetSize({data.DisplaySize, data.DisplaySize}) || !sprite->SetFramePaddingPixels(data.PaddingPixels) ||
        !sprite->GetAnimation2D().SetSpriteSheet(data.Columns, data.Rows, data.FrameCount) ||
        !sprite->GetAnimation2D().Play(data.FramesPerSecond))
    {
        error = "assets/settings/scene_flow.json.loading: invalid sprite settings.";
        return false;
    }
    m_Data = data;
    m_Sprite = std::move(sprite);
    return true;
}

void LoadingScreen::Restart()
{
    if (m_Sprite)
    {
        m_Sprite->GetAnimation2D().Play(m_Data.FramesPerSecond);
    }
}

void LoadingScreen::Update(float deltaTime)
{
    if (m_Sprite)
    {
        m_Sprite->Update(deltaTime);
    }
}

void LoadingScreen::Draw(Renderer& renderer, const std::string& loadError)
{
    ID3D11DeviceContext* context = renderer.GetContext();
    ID3D11RenderTargetView* target = renderer.GetBackBufferTarget();
    if (!context || !target) return;

    constexpr float kBlack[] = {0.0f, 0.0f, 0.0f, 1.0f};
    context->OMSetRenderTargets(1, &target, nullptr);
    context->ClearRenderTargetView(target, kBlack);
    renderer.SetProjection2D();
    renderer.SetDepthMode(Renderer::DepthMode::Disabled);
    renderer.SetBlendMode(Renderer::BlendMode::Alpha);
    renderer.SetCullMode(D3D11_CULL_NONE);
    renderer.SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    if (m_Sprite)
    {
        m_Sprite->GetTransform().SetPosition({width * 0.5f, height * 0.5f, 0.0f});
        m_Sprite->Draw();
    }
    if (!loadError.empty())
    {
        if (TextRenderer* text = renderer.GetTextRenderer())
        {
            TextStyle style;
            style.Size = m_Data.ErrorFontSize;
            style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
            text->SetFont(style);
            text->DrawStringUtf8(m_Data.ErrorText, {0.0f, height * m_Data.ErrorTopRatio}, true);
        }
    }
}
