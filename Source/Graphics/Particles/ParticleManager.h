#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#if defined(_DEBUG)
#include <set>
#endif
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

/// 現在の世界の発射元を所有し、各発射元が自分の粒子を持つ。キャラクターへの参照は持たない。
class ParticleManager final
{
public:
    using EmitterId = std::size_t;
    static constexpr EmitterId kInvalidEmitter = static_cast<EmitterId>(-1);
    // ワールド X/Z の地面の高さ。地面があれば outNormal に法線を返し、無ければ nullopt で outNormal は変えない。followGround の発射元だけが使う。
    using GroundHeightQuery = std::function<std::optional<float>(float x, float z, DirectX::SimpleMath::Vector3& outNormal)>;

    // ===== 準備 =====
    static std::shared_ptr<ParticleManager> GetInstance();
    ~ParticleManager();
    ParticleManager(const ParticleManager&) = delete;
    ParticleManager& operator=(const ParticleManager&) = delete;
    EmitterId CreateEmitter(const ParticleEmitterData& data, std::string& error);
#if defined(_DEBUG)
    void SetEmitterDebugEffectName(EmitterId emitter, const std::string& effectName);
    bool IsEffectDebugGreen(const std::string& effectName) const { return m_DebugGreenEffects.contains(effectName); }
    void SetEffectDebugGreen(const std::string& effectName, bool isEnabled);
    /// 蛍光緑の指定が、エフェクトを改名した後も同じ発射元に効くようにする。
    void RenameDebugEffects(const std::function<void(std::string& effectName)>& rename);
    /// 同名の発射元の設定と素材を差し替える。すべての準備が成功するまで、発射元を変更しない。
    /// 位置、向き、連続発射の有効状態、エフェクトの発射元リストは引き継ぐ。
    /// isFileReload が true なら、更新した発射元の粒子と発射間隔の累積時間を消す。対応する定義がなくなった発射元はそのまま残す。
    bool ReloadEmitterDefinitions(const std::map<std::string, ParticleEmitterData>& definitions, bool isFileReload, std::string& message);
#endif
    /// 地形を知らない粒子側へ、地面の問い合わせを渡す。Game が起動時に一度だけ設定し、Shutdown で外れる。
    void SetGroundHeightQuery(GroundHeightQuery query) { m_GroundHeightQuery = std::move(query); }
    void SetEmitterPosition(EmitterId emitter, const DirectX::SimpleMath::Vector3& position);
    /// 以後に発射する粒子の、出現範囲・初速度・面とモデルの向き。発射済みの粒子は変えない。
    void SetEmitterRotation(EmitterId emitter, const DirectX::SimpleMath::Quaternion& rotation);
    void SetEmitterAttachmentTransform(EmitterId emitter, const DirectX::SimpleMath::Matrix& localToWorld);
    void SetEmitterVelocity(EmitterId emitter, const DirectX::SimpleMath::Vector3& velocity);

    // ===== 開始 =====
    bool HasContinuousEmission(EmitterId emitter) const;
    void SetEmissionEnabled(EmitterId emitter, bool isEnabled);
    /// 現在の burstCount を使って発射する。生存数の上限に達する分は発射しない。
    void EmitBurst(EmitterId emitter);

    // ===== 毎フレーム =====
    void Update(float deltaTime);
    void Draw(const DirectX::SimpleMath::Vector3& sandTint);

    // ===== 終了 =====
    void ClearEmitter(EmitterId emitter);
    void UnregisterEmitter(EmitterId emitter);
    /// 場面切り替え時は発射元も無効にする。Id は再利用しない。
    void Clear();
    void Shutdown();

    // ===== 細部 =====
    std::size_t GetAliveParticleCount(EmitterId emitter) const;

private:
    ParticleManager();

    struct Emitter
    {
        // particles.json の emitters の名前。再読込で同じ定義から作った発射元を探す。
        std::string DefinitionName;
#if defined(_DEBUG)
        std::string DebugEffectName;
#endif
        std::size_t BurstCount = 0;
        ParticleEmitterSettings Settings;
        std::shared_ptr<const Texture> Image;
        std::shared_ptr<const StaticModel> Mesh;
        DirectX::SimpleMath::Vector3 Position{};
        // 前回の更新が終わった時の位置。連続発射の粒子を、そこから今の位置までの移動経路に散らす。
        DirectX::SimpleMath::Vector3 PreviousPosition{};
        DirectX::SimpleMath::Quaternion Rotation = DirectX::SimpleMath::Quaternion::Identity;
        // 発射元の世界速度。InheritVelocity の割合で粒子の初速へ足す。
        DirectX::SimpleMath::Vector3 Velocity{};
        // 設定時は粒子をローカル座標で更新し、追従先の座標系で直交する二面に描く。
        std::optional<DirectX::SimpleMath::Matrix> AttachmentTransform;
        float SpawnAccumulator = 0.0f;
        // この発射元が出した粒子。登録解除後も、消えきるまで発射元ごと残す。
        std::vector<Particle> Particles;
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
#if defined(_DEBUG)
        bool IsDebugGreen = false;
#endif
        bool operator==(const BatchState&) const = default;
    };
    // 描画中だけ使う定数。HLSL の ParticleDraw（b11）と同じ並び。
    struct DrawConstants
    {
        DirectX::SimpleMath::Color Tint{1.0f, 1.0f, 1.0f, 1.0f};
        DirectX::SimpleMath::Vector2 UvOffset{};
        float SoftDistance = 0.0f;
        float Padding0 = 0.0f;
        // 投影行列の _33 と _43。深度バッファの値を視点からの距離へ戻す。
        float ProjectionZScale = 0.0f;
        float ProjectionZOffset = 0.0f;
        float DebugGreenEnabled = 0.0f;
        float Padding1 = 0.0f;
    };
    // 描く順に並べる一粒。Draw の間だけ使い、発射元と粒子は動かさない。
    struct DrawEntry
    {
        float DistanceSquared = 0.0f;
        const Emitter* Source = nullptr;
        Particle* Target = nullptr;
    };

    // ===== 細部 =====
    bool PrepareEmitter(const ParticleEmitterData& data, Emitter& outEmitter, std::string& error);
    bool CreateDrawResources(std::string& error);
    bool IsValidEmitter(EmitterId emitter) const;
    void EmitFrom(Emitter& emitter, std::size_t count, const DirectX::SimpleMath::Vector3& position);
    void SpawnParticle(Emitter& emitter, const DirectX::SimpleMath::Vector3& position);
    DirectX::SimpleMath::Vector3 GenerateVelocity(const ParticleEmitterSettings& settings);
    float RandomFloat(float minValue, float maxValue);
    int RandomInt(int minValue, int maxValue);
    void DrawParticle(const Emitter& emitter, Particle& particle,
        const DirectX::SimpleMath::Vector3& cameraPosition, const DirectX::SimpleMath::Matrix& view,
        const DirectX::SimpleMath::Vector3& sandTint);
    void FlushBatch();
    void ApplyDrawState(const BatchState& state, const DirectX::SimpleMath::Color& tint, const DirectX::SimpleMath::Vector2& uvOffset);

    // 発射元を破棄しても、粒子が消えるまで設定と画像を保持する。
    std::map<EmitterId, Emitter> m_Emitters;
    GroundHeightQuery m_GroundHeightQuery;
#if defined(_DEBUG)
    std::set<std::string> m_DebugGreenEffects;
#endif
    EmitterId m_NextEmitter = 0;
    std::mt19937 m_Random{std::random_device{}()};
    std::shared_ptr<const Shader> m_Shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_DrawBuffer;
    // 描画中に積む板の頂点（ワールド座標）。FlushBatch で送って空にする。
    std::vector<Vertex3D> m_BatchVertices;
    // 遠い順に並べた今回の描画対象。毎回作り直すが、入れ物は使い回す。
    std::vector<DrawEntry> m_DrawOrder;
    BatchState m_BatchState;
    DrawConstants m_FrameConstants;
    // 今回の描画で深度を画像として読めるか。読めない描画先では柔らかい縁を使わない。
    bool m_IsDepthReadable = false;
};
