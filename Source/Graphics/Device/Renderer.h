#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <string>
#include <array>
#include <SimpleMath.h>
#include "Graphics/Settings/LightingSettings.h"
#include "Graphics/Material/AlphaDitherParams.h"

struct InstanceOverride;
struct OutlineSettings;
class Camera;
class TextRenderer;
class Texture;
class Shader;

// DX11 の装置、交換チェーン、描画先を管理する。
class Renderer final
{
public:
    enum class DepthMode { ReadWrite, ReadOnly, Disabled };
    enum class BlendMode { Opaque, Alpha, IsAdditive };
    enum class TextureAddressMode { Wrap, Clamp };
    // 画面の背景色。表示用の sRGB 値。
    static constexpr float kBackgroundColor[4] = {0.08f, 0.10f, 0.14f, 1.0f};
    static std::shared_ptr<Renderer> GetInstance();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    HRESULT Initialize(HWND window, UINT width, UINT height);
    HRESULT Resize(UINT width, UINT height);
    HRESULT SetRenderSize(UINT width, UINT height);
    ID3D11RenderTargetView* GetOutputTarget() const { return m_OutputTarget.Get(); }
    ID3D11ShaderResourceView* GetRenderView() const { return m_RenderView.Get(); }
    UINT GetOutputWidth() const { return m_OutputWidth; }
    UINT GetOutputHeight() const { return m_OutputHeight; }
    HRESULT BeginFrame();
    // 場面の UI 提出後、ImGui の前に文字を描画する。
    HRESULT DrawText();
    HRESULT Present();
    void Shutdown();
    // Game が段階の順序を決め、GPU の共通状態はここで設定する。
    void BeginOpaque(const Camera& camera);
    void BeginTransparent(const Camera& camera);
    void BeginWorldOverlay(const Camera& camera);
    void BeginUI();
    bool BeginLoadingScreen();
    // 自製描画の送出入口。入力の違いは各専用 renderer が設定する。
    void Draw(UINT vertexCount, UINT startVertex = 0);
    void DrawIndexed(UINT indexCount, UINT startIndex = 0, INT baseVertex = 0);
    void DrawInstanced(UINT vertexCount, UINT instanceCount, UINT startVertex = 0, UINT startInstance = 0);
    void SetCamera(const Camera& camera);
    void SetProjection2D();
    void SetViewProjection(const DirectX::SimpleMath::Matrix& view, const DirectX::SimpleMath::Matrix& projection);
    const DirectX::SimpleMath::Vector3& GetCameraPosition() const { return m_CameraPosition; }
    const DirectX::SimpleMath::Matrix& GetViewMatrix() const { return m_Matrices.View; }
    const DirectX::SimpleMath::Matrix& GetProjectionMatrix() const { return m_Matrices.Projection; }
    void SetWorldMatrix(const DirectX::SimpleMath::Matrix& world);
    // 共用バッファへ描画直前に上書きする。オブジェクトごとの GPU バッファは作らない。
    void SetInstanceOverride(const InstanceOverride& instanceOverride);
    // 同じ Toon Shader で本体と外輪郭を描き分ける。設定はオブジェクトから借用する。
    void SetModelOutline(const OutlineSettings& settings, bool isDrawingOutline);
    // 場面の光源・Toon 設定と、オブジェクトごとの顔・透過設定を描画直前に渡す。
    void SetDirectionalLight(const DirectionalLightSettings& light);
    void SetToonParams(const ToonSettings& params);
    // 場面の Toon 設定を結び、顔 SDF は初期状態へ戻す。
    // Lucian はこの後に Head の姿勢と SDF 画像を別途設定する。
    void BindToonForDraw();
    // shadowOrigin は外部の投影を調べる頭部の位置。そこから光源方向へ shadowSampleOffset だけずらして取得する。
    void SetFaceSDF(
        const DirectX::SimpleMath::Vector3& forward,
        const DirectX::SimpleMath::Vector3& right,
        const DirectX::SimpleMath::Vector3& up,
        bool isEnabled,
        const DirectX::SimpleMath::Vector3& shadowOrigin,
        bool isCastShadowEnabled,
        float shadowSampleOffset);
    // cameraOpacity は物体ごとの実行時の不透明度。設定値とは別に、描画のたびに渡す。
    void BindAlphaDither(const AlphaDitherParams& params, float cameraOpacity = 1.0f);
    // Lucian 以外のモデルの近距離フェード。遠距離フェードは使わない。
    void SetDefaultAlphaDither(const AlphaDitherParams& params) { m_DefaultAlphaDither = params; }
    const AlphaDitherParams& GetDefaultAlphaDither() const { return m_DefaultAlphaDither; }
    void BindAlphaDitherWithoutFarFade(float cameraOpacity = 1.0f);
    void SetDepthMode(DepthMode mode);
    // ReadWrite で深度を書いた画素へ、同時に書く stencil 値。既定は 0。
    // 地形は kStencilGroundDecalReceiver を書き、地面へ投影する予告圈はその画素だけに映る。
    void SetStencilReference(UINT reference);
    static constexpr UINT kStencilGroundDecalReceiver = 1;
    void SetBlendMode(BlendMode mode);
    void SetCullMode(D3D11_CULL_MODE mode);
    void SetTextureAddressMode(TextureAddressMode mode);
#if defined(_DEBUG)
    // 頂点の法線表示だけ追加し、モデルの描画状態は呼び出し前へ戻す。
    void SetNormalDebug(bool isEnabled, float length);
    void DrawVertexNormals(UINT vertexCount, bool isSkinned);
#endif

    // フォント設定・文字提出は TextRenderer 側へ委譲する。
    TextRenderer* GetTextRenderer() const { return m_TextRenderer.get(); }

    ID3D11Device* GetDevice() const { return m_Device.Get(); }
    ID3D11DeviceContext* GetContext() const { return m_Context.Get(); }
    // HDR パスが画面と深度を借用する。所有権は Renderer に残る。
    ID3D11RenderTargetView* GetBackBufferTarget() const { return m_RenderTarget.Get(); }
    ID3D11DepthStencilView* GetDepthTarget() const { return m_DepthTarget.Get(); }
    // 深度を書かない描画で、同じ深度を読みながら判定にも使う（粒子の柔らかい縁）。
    ID3D11DepthStencilView* GetReadOnlyDepthTarget() const { return m_ReadOnlyDepthTarget.Get(); }
    ID3D11ShaderResourceView* GetDepthShaderResource() const { return m_DepthShaderResource.Get(); }
    // 画面と深度を描画先に戻す。Tone Mapping 後の半透明・UI 描画で使う。
    void BindBackBuffer();
    UINT GetWidth() const { return m_Width; }
    UINT GetHeight() const { return m_Height; }
    const std::string& GetAdapterName() const { return m_AdapterName; }

private:
    Renderer();
    HRESULT CreateRenderTarget();
    HRESULT CreateOutputTarget();
    HRESULT Create3DResources();
    struct MatrixBufferData
    {
        // HLSL は row_major。CPU と同じ行列配置なので転置しない。
        DirectX::SimpleMath::Matrix World = DirectX::SimpleMath::Matrix::Identity;
        DirectX::SimpleMath::Matrix View = DirectX::SimpleMath::Matrix::Identity;
        DirectX::SimpleMath::Matrix Projection = DirectX::SimpleMath::Matrix::Identity;
    };
    struct FaceSDFBufferData
    {
        DirectX::SimpleMath::Vector4 Forward;
        DirectX::SimpleMath::Vector4 Right;
        DirectX::SimpleMath::Vector4 Up;
        // x: SDF 有効、y: 外部投影有効、z: 投影の取得点の偏移量。
        DirectX::SimpleMath::Vector4 Options;
        DirectX::SimpleMath::Vector4 ShadowOrigin;
    };
    struct AlphaDitherBufferData
    {
        DirectX::SimpleMath::Vector4 CameraPosition;
        float NearFadeEnd;
        float NearFadeStart;
        float FarFadeStart;
        float FarFadeEnd;
        float ScreenWidth;
        float ScreenHeight;
        float PatternSize;
        float CameraOpacity;
    };

#if defined(_DEBUG)
    struct NormalDebugBufferData
    {
        float Length = 0.05f;
        float Padding[3]{};
    };
#endif

    struct OutlineBufferData
    {
        DirectX::SimpleMath::Vector4 Color{};
        float NearDistance = 0.0f;
        float FarDistance = 0.0f;
        float NearExpansion = 0.0f;
        float FarExpansion = 0.0f;
        float DrawingEnabled = 0.0f;
        DirectX::SimpleMath::Vector3 Padding{};
    };

    std::unique_ptr<TextRenderer> m_TextRenderer;
    Microsoft::WRL::ComPtr<ID3D11Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_Context;
    Microsoft::WRL::ComPtr<IDXGISwapChain> m_SwapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_RenderTarget;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_OutputTarget;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_RenderView;
    Microsoft::WRL::ComPtr<IDXGISurface> m_RenderSurface;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_DepthTarget;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_ReadOnlyDepthTarget;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_DepthShaderResource;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MatrixBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_InstanceOverrideBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_OutlineBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_LightBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ToonBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_FaceSDFBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_AlphaDitherBuffer;
    std::shared_ptr<const Texture> m_DitherTexture;
    AlphaDitherParams m_DefaultAlphaDither{};
#if defined(_DEBUG)
    std::shared_ptr<const Shader> m_NormalDebugStaticShader;
    std::shared_ptr<const Shader> m_NormalDebugSkinnedShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_NormalDebugBuffer;
    bool m_IsNormalDebugEnabled = false;
#endif
    ToonSettings m_ToonParams;
    std::array<Microsoft::WRL::ComPtr<ID3D11DepthStencilState>, 3> m_DepthStates;
    DepthMode m_DepthMode = DepthMode::ReadWrite;
    UINT m_StencilReference = 0;
    std::array<Microsoft::WRL::ComPtr<ID3D11BlendState>, 3> m_BlendStates;
    std::array<Microsoft::WRL::ComPtr<ID3D11RasterizerState>, 3> m_CullStates;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_Sampler;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_ClampSampler;
    DirectX::SimpleMath::Vector3 m_CameraPosition{};
    MatrixBufferData m_Matrices;
    std::string m_AdapterName;
    UINT m_OutputWidth = 0;
    UINT m_OutputHeight = 0;
    UINT m_Width = 0;
    UINT m_Height = 0;
};
