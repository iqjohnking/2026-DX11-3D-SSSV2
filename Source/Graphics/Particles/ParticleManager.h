#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>
#include <d3d11.h>
#include <wrl/client.h>
#include "Graphics/Model/Vertex3D.h"
#include "Graphics/Particles/Particle.h"
#include "Graphics/Particles/ParticleEffectData.h"

class Shader;
class StaticModel;
class Texture;

// 現在の世界の粒子を所有する。発射元やキャラクターへの参照は持たない。
class ParticleManager final
{
public:
    using EmitterId = ParticleEmitterId;
    static constexpr EmitterId kInvalidEmitter = kInvalidParticleEmitter;
    // ワールド X/Z の地面の高さ。地面が無ければ nullopt。followGround の層だけが使う。
    using GroundHeightQuery = std::function<std::optional<float>(float x, float z)>;

    // ===== 準備 =====
    static std::shared_ptr<ParticleManager> GetInstance();
    ~ParticleManager();
    ParticleManager(const ParticleManager&) = delete;
    ParticleManager& operator=(const ParticleManager&) = delete;
    EmitterId CreateEmitter(const ParticleEffectLayerData& layer, std::string& error);
#if defined(_DEBUG)
    // 層（名前→内容）を、同じ層名で作った発射元へ差し替える。位置・向き・再生状態は保つ。
    // エフェクトの構成（層の並び・loop）は作り直すまで変わらない。失敗時は何も変えない。
    // isFileReload はファイル全体の読み直し：出ている粒子を消し、ファイルから消えた層の数を message に書く。
    bool ReloadLayers(const std::map<std::string, ParticleEffectLayerData>& layers, bool isFileReload, std::string& message);
#endif
    // 地形を知らない粒子側へ、場面が地面の問い合わせを渡す。Clear で外れる。
    void SetGroundHeightQuery(GroundHeightQuery query) { m_GroundHeightQuery = std::move(query); }
    void SetEmitterPosition(EmitterId emitter, const DirectX::SimpleMath::Vector3& position);
    // 以後に発射する粒子の、出現範囲・初速度・面とモデルの向き。発射済みの粒子は変えない。
    void SetEmitterRotation(EmitterId emitter, const DirectX::SimpleMath::Quaternion& rotation);
    void SetEmitterAttachmentTransform(EmitterId emitter, const DirectX::SimpleMath::Matrix& localToWorld);
    void SetEmitterVelocity(EmitterId emitter, const DirectX::SimpleMath::Vector3& velocity);

    // ===== 開始 =====
    void SetEmissionEnabled(EmitterId emitter, bool isEnabled);
    void Emit(EmitterId emitter, std::size_t count);
    // 層の burstCount 個を発射する。再読込で burstCount が変わっても追従する。
    void EmitBurst(EmitterId emitter);

    // ===== 毎フレーム =====
    void Update(float deltaTime);
    void Draw();

    // ===== 終了 =====
    void ClearEmitter(EmitterId emitter);
    void UnregisterEmitter(EmitterId emitter);
    // 場面切り替え時は発射元も無効にする。Id は再利用しない。
    void Clear();
    void Shutdown();

    // ===== 細部 =====
    std::size_t GetAliveParticleCount() const { return m_Particles.size(); }
    std::size_t GetAliveParticleCount(EmitterId emitter) const;

private:
    ParticleManager();

    struct Emitter
    {
        // particles.json の層名。再読込で同じ層の発射元を探す。
        std::string LayerName;
        std::size_t BurstCount = 0;
        ParticleEmitterSettings Settings;
        std::vector<std::shared_ptr<const Texture>> Textures;
        std::shared_ptr<const StaticModel> Mesh;
        DirectX::SimpleMath::Vector3 Position{};
        DirectX::SimpleMath::Quaternion Rotation = DirectX::SimpleMath::Quaternion::Identity;
        // 発射元の世界速度。InheritVelocity の割合で粒子の初速へ足す。
        DirectX::SimpleMath::Vector3 Velocity{};
        // 設定時は粒子をローカル座標で更新し、追従先の座標系で直交する二面に描く。
        std::optional<DirectX::SimpleMath::Matrix> AttachmentTransform;
        float SpawnAccumulator = 0.0f;
        std::size_t AliveCount = 0;
        bool IsRegistered = true;
        bool IsEmissionEnabled = false;
    };
    // 同じ画像・混色・深度の薄め方・画像の貼り方の板をまとめて一回で描く。
    struct BatchState
    {
        const Texture* BatchTexture = nullptr;
        bool IsAdditive = false;
        bool IsWrapped = false;
        float SoftDistance = 0.0f;
        bool IsEroded = false;
        bool operator==(const BatchState&) const = default;
    };
    // 描画中だけ使う定数。HLSL の ParticleDraw（b11）と同じ並び。
    struct DrawConstants
    {
        DirectX::SimpleMath::Color Tint{1.0f, 1.0f, 1.0f, 1.0f};
        DirectX::SimpleMath::Vector2 UvOffset{};
        float SoftDistance = 0.0f;
        // 1 は侵蝕あり。門檻は各頂点の Uv1.x。
        float ErosionEnabled = 0.0f;
        // 投影行列の _33 と _43。深度バッファの値を視点からの距離へ戻す。
        float ProjectionZScale = 0.0f;
        float ProjectionZOffset = 0.0f;
        DirectX::SimpleMath::Vector2 Padding1{};
    };

    // ===== 細部 =====
    bool PrepareEmitter(const ParticleEffectLayerData& layer, Emitter& outEmitter, std::string& error);
    bool CreateDrawResources(std::string& error);
    bool IsValidEmitter(EmitterId emitter) const;
    void SpawnParticle(EmitterId emitter);
    DirectX::SimpleMath::Vector3 GenerateVelocity(const ParticleEmitterSettings& settings);
    float RandomFloat(float minValue, float maxValue);
    int RandomInt(int minValue, int maxValue);
    void FlushBatch();
    void ApplyDrawState(const BatchState& state, const DirectX::SimpleMath::Color& tint, const DirectX::SimpleMath::Vector2& uvOffset);

    // 発射元を破棄しても、粒子が消えるまで設定と画像を保持する。
    std::map<EmitterId, Emitter> m_Emitters;
    std::vector<Particle> m_Particles;
    GroundHeightQuery m_GroundHeightQuery;
    EmitterId m_NextEmitter = 0;
    std::mt19937 m_Random{std::random_device{}()};
    std::shared_ptr<const Shader> m_Shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_DrawBuffer;
    // 描画中に積む板の頂点（ワールド座標）。FlushBatch で送って空にする。
    std::vector<Vertex3D> m_BatchVertices;
    BatchState m_BatchState;
    DrawConstants m_FrameConstants;
    // 今回の描画で深度を画像として読めるか。読めない描画先では柔らかい縁を使わない。
    bool m_IsDepthReadable = false;
};
