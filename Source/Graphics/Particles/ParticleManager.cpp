#include "Graphics/Particles/ParticleManager.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Model/StaticModel.h"

#include "Math/MathUtil.h"

#include "Resource/ResourceManager.h"

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Matrix;
using DirectX::SimpleMath::Quaternion;
using DirectX::SimpleMath::Vector2;
using DirectX::SimpleMath::Vector3;

namespace
{
    constexpr float kEpsilon = 0.0001f;

    // 一回に送る板の上限。超えたら途中で送り、続きを積む。
    constexpr std::size_t kMaxBatchQuads = 2048;
    constexpr std::size_t kVerticesPerQuad = 6;
    // Update 一回で発射間隔を消化する上限。超えたら溜まった時間を捨てる。
    constexpr int kMaxSpawnStepsPerFrame = 64;

    // 呼び出し元の描画状態と描画先を保存し、破棄時に戻す。
    struct DrawStateBackup
    {
        explicit DrawStateBackup(ID3D11DeviceContext* context) : Context(context)
        {
            Context->OMGetBlendState(Blend.GetAddressOf(), Factors, &Mask);
            Context->OMGetDepthStencilState(Depth.GetAddressOf(), &Stencil);
            Context->RSGetState(Raster.GetAddressOf());
            Context->PSGetSamplers(ShaderSlots::DefaultSampler, 1, Sampler.GetAddressOf());
            Context->OMGetRenderTargets(1, Target.GetAddressOf(), DepthTarget.GetAddressOf());
        }
        ~DrawStateBackup()
        {
            ID3D11RenderTargetView* targetView = Target.Get();
            Context->OMSetRenderTargets(1, &targetView, DepthTarget.Get());
            Context->OMSetBlendState(Blend.Get(), Factors, Mask);
            Context->OMSetDepthStencilState(Depth.Get(), Stencil);
            Context->RSSetState(Raster.Get());
            ID3D11SamplerState* restoredSampler = Sampler.Get();
            Context->PSSetSamplers(ShaderSlots::DefaultSampler, 1, &restoredSampler);
        }
        DrawStateBackup(const DrawStateBackup&) = delete;
        DrawStateBackup& operator=(const DrawStateBackup&) = delete;

        ID3D11DeviceContext* Context;
        Microsoft::WRL::ComPtr<ID3D11BlendState> Blend;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> Depth;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> Raster;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> Sampler;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> Target;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> DepthTarget;
        FLOAT Factors[4]{};
        UINT Mask = 0;
        UINT Stencil = 0;
    };

    // 寿命の進度から連番の何枚目を使うか。equalDuration は各枚を同じ長さで表示する。
    int FrameAtProgress(float progress, int count, bool isEqualDuration, float offset = 0.0f)
    {
        const int span = isEqualDuration ? count : count - 1;
        return static_cast<int>(std::clamp(progress * span + offset, 0.0f, static_cast<float>(count - 1)));
    }

    float ApplyCurve(ParticleCurve curve, float progress)
    {
        switch (curve)
        {
        case ParticleCurve::EaseIn: return progress * progress;
        case ParticleCurve::EaseOut: return 1.0f - (1.0f - progress) * (1.0f - progress);
        case ParticleCurve::SmoothStep: return progress * progress * (3.0f - 2.0f * progress);
        case ParticleCurve::Linear: break;
        }
        return progress;
    }

    // 寿命の進度での見た目。大きさは曲線で、色は寿命に比例して、透明度は淡出の区間を曲線で変える。
    struct ParticleLook
    {
        Color Tint;
        // 軸ごとの大きさ（倍率をかけ済み）。
        Vector3 Axes;
        Vector2 UvScroll;
        bool IsWrapped = false;
        bool IsEroded = false;
        float Erosion = 0.0f;
    };

    ParticleLook CalculateLook(const Particle& particle, const ParticleEmitterSettings& settings, float progress)
    {
        ParticleLook look;
        const float scaleProgress = ApplyCurve(settings.ScaleCurve, progress);
        const float scale = particle.StartScale + (particle.EndScale - particle.StartScale) * scaleProgress;
        look.Axes = Vector3::Lerp(settings.StartScaleAxes, settings.EndScaleAxes, scaleProgress) * scale;
        Color color = Color::Lerp(particle.StartColor, particle.EndColor, progress);
        float alphaProgress = 0.0f;
        if (settings.FadeOutStart < 1.0f && progress > settings.FadeOutStart)
        {
            alphaProgress = (progress - settings.FadeOutStart) / (1.0f - settings.FadeOutStart);
        }
        alphaProgress = ApplyCurve(settings.AlphaCurve, alphaProgress);
        color.w = particle.StartColor.w + (particle.EndColor.w - particle.StartColor.w) * alphaProgress;
        if (settings.FadeInEnd > 0.0f && progress < settings.FadeInEnd)
        {
            color.w *= progress / settings.FadeInEnd;
        }
        // 設定色の補間は従来どおり行い、描画時に RGB だけをリニアへ変換する。
        color = ColorSpace::SrgbToLinear(color);
        color.w = MathUtil::Clamp01(color.w);
        look.Tint = color;
        look.UvScroll = settings.UvScroll * particle.Age;
        look.IsWrapped = settings.UvScroll != Vector2::Zero;
        // 侵蝕の門檻は寿命で上がる。モデルは自身の UV1 を持つため使わない（読み込み時にも拒否する）。
        look.IsEroded = settings.IsErosionEnabled && settings.Facing != ParticleFacing::Mesh;
        look.Erosion = look.IsEroded ?
            settings.ErosionStart + (settings.ErosionEnd - settings.ErosionStart) * ApplyCurve(settings.ErosionCurve, progress) : 0.0f;
        return look;
    }

    // 板に貼るアトラスのコマ。
    struct AtlasCell
    {
        Vector2 UvPosition;
        Vector2 UvSize;
        // コマの縦横比（高さ / 幅）。使わない設定では 1。
        float FrameAspectRatio = 1.0f;
    };

    // 留め白が大きくても、コマの UV をゼロや負の幅にしない。
    AtlasCell CalculateAtlasCell(const Particle& particle, const ParticleEmitterSettings& settings, const Texture& texture,
        float progress, const Vector2& uvScroll)
    {
        float frameProgress = progress;
        if (settings.AnimationLoopSeconds > 0.0f)
        {
            frameProgress = std::fmod(particle.Age, settings.AnimationLoopSeconds) / settings.AnimationLoopSeconds;
        }
        const int relativeFrame = settings.IsAtlasFrameRandom ? particle.AtlasFrame :
            FrameAtProgress(frameProgress, settings.FrameCount, settings.IsTextureSequenceEnabled, particle.FrameOffset);
        const int frame = settings.AtlasFrameStart + particle.AtlasRow * settings.AtlasColumns + relativeFrame;
        const Vector2 cellSize(1.0f / settings.AtlasColumns, 1.0f / settings.AtlasRows);
        const Vector2 padding(std::min(static_cast<float>(settings.AtlasPaddingPixels) / texture.GetWidth(), cellSize.x * 0.499f),
            std::min(static_cast<float>(settings.AtlasPaddingPixels) / texture.GetHeight(), cellSize.y * 0.499f));
        AtlasCell cell;
        cell.UvPosition = Vector2((frame % settings.AtlasColumns) * cellSize.x, (frame / settings.AtlasColumns) * cellSize.y) +
            padding + uvScroll;
        cell.UvSize = cellSize - padding * 2.0f;
        if (settings.IsFrameAspectRatioUsed)
        {
            cell.FrameAspectRatio = (static_cast<float>(texture.GetHeight()) * cellSize.y) / (static_cast<float>(texture.GetWidth()) * cellSize.x);
        }
        return cell;
    }

    // 面をカメラへ向けた座標系。上下は世界の上方向を基準にする（SpriteBillboard と同じ決め方）。
    Matrix BuildFacingFrame(const Vector3& position, const Vector3& cameraPosition, const Matrix& view)
    {
        Vector3 forward = position - cameraPosition;
        // カメラと同じ位置にある場合も、ゼロ長のベクトルを正規化しない。
        if (forward.LengthSquared() < 1.0e-6f)
        {
            forward = {view._13, view._23, view._33};
        }
        forward.Normalize();
        Vector3 right = Vector3::Up.Cross(forward);
        // 真上・真下では、カメラの右方向を使って姿勢を安定させる。
        if (right.LengthSquared() < 1.0e-6f)
        {
            right = {view._11, view._21, view._31};
        }
        right.Normalize();
        const Vector3 up = forward.Cross(right);
        return Matrix(right.x, right.y, right.z, 0.0f, up.x, up.y, up.z, 0.0f,
            forward.x, forward.y, forward.z, 0.0f, position.x, position.y, position.z, 1.0f);
    }

    // 横軸を移動方向にそろえ、面をできるだけカメラへ向けた座標系。移動方向が視線と重なる場合は作れない。
    std::optional<Matrix> BuildVelocityFrame(const Vector3& position, const Vector3& velocity, const Vector3& cameraPosition)
    {
        Vector3 direction = velocity;
        Vector3 toCamera = cameraPosition - position;
        if (direction.LengthSquared() < 1.0e-6f || toCamera.LengthSquared() < 1.0e-6f) return std::nullopt;

        direction.Normalize();
        toCamera.Normalize();
        Vector3 up = toCamera.Cross(direction);
        if (up.LengthSquared() < 1.0e-6f) return std::nullopt;

        up.Normalize();
        const Vector3 normal = direction.Cross(up);
        return Matrix(direction.x, direction.y, direction.z, 0.0f, up.x, up.y, up.z, 0.0f,
            normal.x, normal.y, normal.z, 0.0f, position.x, position.y, position.z, 1.0f);
    }

    // 地面に寝かせた座標系。横軸は direction の水平成分を、その向きの坂だけ傾けたもの。左右には傾けない。
    // 水平成分がほぼ無ければ作れない。
    std::optional<Matrix> BuildGroundFrame(const Vector3& position, const Vector3& direction, const Vector3& groundNormal)
    {
        Vector3 along(direction.x, 0.0f, direction.z);
        if (along.LengthSquared() < 1.0e-6f) return std::nullopt;

        along.Normalize();
        const Vector3 side = along.Cross(Vector3::Up);
        along.y = -(groundNormal.x * along.x + groundNormal.z * along.z) / groundNormal.y;
        along.Normalize();
        const Vector3 up = side.Cross(along);
        return Matrix(along.x, along.y, along.z, 0.0f, side.x, side.y, side.z, 0.0f,
            up.x, up.y, up.z, 0.0f, position.x, position.y, position.z, 1.0f);
    }

    // 板を置く座標系。TriPlane は 3 枚、Cross は 2 枚、ほかは 1 枚。
    struct PlaneFrames
    {
        Matrix Frames[3] = {};
        std::size_t Count = 1;
        bool IsTriPlane = false;
        // Velocity と Ground で、速度に応じて長手へ足す長さ。
        float Stretch = 0.0f;
    };

    // 追従先がある場合は、局所座標の位置と速度を追従先の世界へ移してから向きを決める。
    PlaneFrames BuildPlaneFrames(const Particle& particle, const ParticleEmitterSettings& settings, const Matrix& attachment,
        const Vector3& cameraPosition, const Matrix& view)
    {
        PlaneFrames planes;
        const Vector3 worldPosition = Vector3::Transform(particle.Position, attachment);
        std::optional<Matrix> alignedFrame;
        switch (settings.Facing)
        {
        case ParticleFacing::TriPlane:
        {
            const Vector3 rotation = settings.TriPlaneRotationDegrees * (DirectX::XM_PI / 180.0f);
            const Matrix localOrientation = Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z);
            const Matrix particleFrame = Matrix::CreateFromQuaternion(particle.Orientation) * Matrix::CreateTranslation(particle.Position) * attachment;
            const Matrix triPlaneFrame = localOrientation * particleFrame;
            // XY・XZ・YZ の板は中心を共有し、3 枚まとめて回す。
            planes.Frames[0] = triPlaneFrame;
            planes.Frames[1] = Matrix::CreateRotationX(DirectX::XM_PIDIV2) * triPlaneFrame;
            planes.Frames[2] = Matrix::CreateRotationY(DirectX::XM_PIDIV2) * triPlaneFrame;
            planes.Count = 3;
            planes.IsTriPlane = true;
            return planes;
        }
        case ParticleFacing::Cross:
        {
            const Matrix particleFrame = Matrix::CreateFromQuaternion(particle.Orientation) * Matrix::CreateTranslation(particle.Position) * attachment;
            // 板ごとの面内回転とは別に、2 枚の交線を軸に両方を回す。
            const float crossRoll = DirectX::XMConvertToRadians(settings.CrossRollDegrees);
            planes.Frames[0] = Matrix::CreateRotationX(crossRoll) * particleFrame;
            planes.Frames[1] = Matrix::CreateRotationX(crossRoll + DirectX::XM_PIDIV2) * particleFrame;
            planes.Count = 2;
            return planes;
        }
        case ParticleFacing::Velocity:
        {
            const Vector3 worldVelocity = Vector3::TransformNormal(particle.Velocity, attachment);
            alignedFrame = BuildVelocityFrame(worldPosition, worldVelocity, cameraPosition);
            planes.Stretch = worldVelocity.Length() * settings.VelocityStretch;
            break;
        }
        case ParticleFacing::Ground:
        {
            // 速度の水平成分で向きと伸びを決める。止まった粒子は発射時の向きの局部 +X に寝かせる。
            Vector3 worldVelocity = Vector3::TransformNormal(particle.Velocity, attachment);
            worldVelocity.y = 0.0f;
            alignedFrame = BuildGroundFrame(worldPosition, worldVelocity, particle.GroundNormal);
            if (!alignedFrame)
            {
                alignedFrame = BuildGroundFrame(worldPosition,
                    Vector3::TransformNormal(Vector3::Transform(Vector3::UnitX, particle.Orientation), attachment), particle.GroundNormal);
            }
            if (!alignedFrame)
            {
                alignedFrame = BuildGroundFrame(worldPosition, Vector3::UnitX, particle.GroundNormal);
            }
            planes.Stretch = worldVelocity.Length() * settings.VelocityStretch;
            break;
        }
        case ParticleFacing::Axis:
        case ParticleFacing::AxisY:
        {
            // 長手は発射時の向きの局部 +X（AxisY は +Y）。速度が 0 でも向きが残る。
            const Vector3 localAxis = settings.Facing == ParticleFacing::AxisY ? Vector3::UnitY : Vector3::UnitX;
            const Vector3 worldAxis = Vector3::TransformNormal(Vector3::Transform(localAxis, particle.Orientation), attachment);
            alignedFrame = BuildVelocityFrame(worldPosition, worldAxis, cameraPosition);
            break;
        }
        case ParticleFacing::CameraPlane:
            // ビュー行列の軸を使い、粒子の位置にかかわらずカメラの平面と平行にする。
            planes.Frames[0] = Matrix(view._11, view._21, view._31, 0.0f,
                view._12, view._22, view._32, 0.0f,
                view._13, view._23, view._33, 0.0f,
                worldPosition.x, worldPosition.y, worldPosition.z, 1.0f);
            return planes;
        // Mesh は板を作らないため呼ばれない。
        case ParticleFacing::Mesh:
            break;
        }
        // 向きを決められなかった板は、カメラの位置へ向ける。
        planes.Frames[0] = alignedFrame ? *alignedFrame : BuildFacingFrame(worldPosition, cameraPosition, view);
        return planes;
    }

    // 板ごとに三角形 2 つ分の頂点を積む。
    void AppendPlaneQuads(std::vector<Vertex3D>& vertices, const PlaneFrames& planes, const ParticleLook& look, const AtlasCell& cell,
        float rotation)
    {
        constexpr Vector2 kCorners[] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f}};
        // 二つの三角形（左上・右上・左下、左下・右上・右下）。
        constexpr int kQuadOrder[kVerticesPerQuad] = {0, 1, 2, 2, 1, 3};
        const float width = look.Axes.x + planes.Stretch;
        const float height = look.Axes.y * cell.FrameAspectRatio;
        Vector2 sizes[3] = {{width, height}, {width, height}, {}};
        if (planes.IsTriPlane)
        {
            sizes[1] = Vector2(width, look.Axes.z * cell.FrameAspectRatio);
            sizes[2] = Vector2(look.Axes.z, height);
        }
        // 共通頂点は下が +Y。ワールドの上方向へ合わせるため Y を反転し、面の中で回す（SpriteBillboard と同じ）。
        const Matrix spin = Matrix::CreateRotationZ(-rotation);
        for (std::size_t frameIndex = 0; frameIndex < planes.Count; ++frameIndex)
        {
            const Vector2& size = sizes[frameIndex];
            const Matrix world = Matrix::CreateScale(size.x, -size.y, 1.0f) * spin * planes.Frames[frameIndex];
            Vertex3D quad[4]{};
            for (std::size_t corner = 0; corner < std::size(kCorners); ++corner)
            {
                quad[corner].Position = Vector3::Transform(Vector3(kCorners[corner].x - 0.5f, kCorners[corner].y - 0.5f, 0.0f), world);
                quad[corner].Color = look.Tint;
                quad[corner].Uv = cell.UvPosition + kCorners[corner] * cell.UvSize;
                quad[corner].Uv1 = Vector2(look.Erosion, 0.0f);
            }
            for (const int corner : kQuadOrder)
            {
                vertices.push_back(quad[corner]);
            }
        }
    }
}

// ===== 準備 =====

std::shared_ptr<ParticleManager> ParticleManager::GetInstance()
{
    static const std::shared_ptr<ParticleManager> instance = std::shared_ptr<ParticleManager>(new ParticleManager());
    return instance;
}

ParticleManager::ParticleManager() = default;

ParticleManager::~ParticleManager() = default;

ParticleManager::EmitterId ParticleManager::CreateEmitter(const ParticleEmitterData& data, std::string& error)
{
    Emitter emitter;
    if (!PrepareEmitter(data, emitter, error) || !CreateDrawResources(error)) return kInvalidEmitter;

    const EmitterId id = m_NextEmitter++;
    m_Emitters.emplace(id, std::move(emitter));
    return id;
}

#if defined(_DEBUG)
void ParticleManager::SetEmitterDebugEffectName(EmitterId emitter, const std::string& effectName)
{
    if (const auto found = m_Emitters.find(emitter); found != m_Emitters.end())
    {
        found->second.DebugEffectName = effectName;
    }
}

void ParticleManager::SetEffectDebugGreen(const std::string& effectName, bool isEnabled)
{
    if (isEnabled)
    {
        m_DebugGreenEffects.insert(effectName);
    }
    else
    {
        m_DebugGreenEffects.erase(effectName);
    }
}

bool ParticleManager::ReloadEmitterDefinitions(const std::map<std::string, ParticleEmitterData>& definitions, bool isFileReload, std::string& message)
{
    // 全部の発射元の素材を読めてから差し替える。途中で失敗したら何も変えない。
    std::vector<std::pair<EmitterId, Emitter>> prepared;
    std::size_t missingCount = 0;
    for (const auto& [id, emitter] : m_Emitters)
    {
        if (emitter.DefinitionName.empty()) continue;

        const std::map<std::string, ParticleEmitterData>::const_iterator found = definitions.find(emitter.DefinitionName);
        if (found == definitions.end())
        {
            missingCount += isFileReload ? 1 : 0;
            continue;
        }
        Emitter next;
        if (!PrepareEmitter(found->second, next, message))
        {
            message = "Emitter " + emitter.DefinitionName + ": " + message;
            return false;
        }
        prepared.emplace_back(id, std::move(next));
    }
    for (auto& [id, next] : prepared)
    {
        Emitter& emitter = m_Emitters.at(id);
        emitter.Settings = next.Settings;
        emitter.Textures = std::move(next.Textures);
        emitter.Mesh = std::move(next.Mesh);
        emitter.BurstCount = next.BurstCount;
        // 残す粒子が前の設定で選んだ行・コマを、新しいアトラスの範囲に収める。行を選ばない設定なら 0 行目へ戻す。
        for (Particle& particle : emitter.Particles)
        {
            particle.AtlasRow = emitter.Settings.IsAtlasRowRandom
                ? std::clamp(particle.AtlasRow, 0, std::max(emitter.Settings.AtlasRows - 1, 0)) : 0;
            particle.AtlasFrame = std::clamp(particle.AtlasFrame, 0, std::max(emitter.Settings.FrameCount - 1, 0));
        }
    }
    // ファイルからの読み直しでは、古い設定で作った粒子（画像・コマの番号）を消す。
    // 編集中の反映では消さず、出ている粒子のまま変化を見せる（描画は画像番号を範囲内に丸める）。
    if (isFileReload)
    {
        for (const auto& [id, next] : prepared)
        {
            ClearEmitter(id);
        }
    }
    message = "Reloaded " + std::to_string(prepared.size()) + " particle emitters.";
    if (missingCount > 0)
    {
        message += " " + std::to_string(missingCount) + " use emitters no longer in the file and were left unchanged.";
    }
    return true;
}
#endif

void ParticleManager::SetEmitterPosition(EmitterId emitter, const Vector3& position)
{
    if (!IsValidEmitter(emitter))
    {
        return;
    }

    Emitter& source = m_Emitters.at(emitter);
    // 発射直後の粒子だけ、発射元の移動分を足して一緒に運ぶ。局所座標で動く追従先付きの発射元は対象外。
    if (source.Settings.FollowSeconds > 0.0f && !source.AttachmentTransform && position != source.Position)
    {
        const Vector3 delta = position - source.Position;
        for (Particle& particle : source.Particles)
        {
            if (particle.Age < source.Settings.FollowSeconds)
            {
                particle.Position += delta;
            }
        }
    }
    source.Position = position;
}

void ParticleManager::SetEmitterRotation(EmitterId emitter, const Quaternion& rotation)
{
    if (IsValidEmitter(emitter))
    {
        Quaternion normalized = rotation;
        normalized.Normalize();
        m_Emitters.at(emitter).Rotation = normalized;
    }
}

void ParticleManager::SetEmitterAttachmentTransform(EmitterId emitter, const Matrix& localToWorld)
{
    if (IsValidEmitter(emitter))
    {
        m_Emitters.at(emitter).AttachmentTransform = localToWorld;
    }
}

void ParticleManager::SetEmitterVelocity(EmitterId emitter, const Vector3& velocity)
{
    if (IsValidEmitter(emitter))
    {
        m_Emitters.at(emitter).Velocity = velocity;
    }
}

// ===== 開始 =====

void ParticleManager::SetEmissionEnabled(EmitterId id, bool isEnabled)
{
    if (IsValidEmitter(id))
    {
        m_Emitters.at(id).IsEmissionEnabled = isEnabled;
    }
}

void ParticleManager::Emit(EmitterId emitter, std::size_t count)
{
    if (!IsValidEmitter(emitter))
    {
        return;
    }

    Emitter& source = m_Emitters.at(emitter);
    const std::size_t alive = source.Particles.size();
    const std::size_t remaining = (source.Settings.MaxParticles > alive) ? source.Settings.MaxParticles - alive : 0;
    const std::size_t spawnCount = std::min(count, remaining);
    for (std::size_t i = 0; i < spawnCount; ++i)
    {
        SpawnParticle(source);
    }
}

void ParticleManager::EmitBurst(EmitterId emitter)
{
    if (IsValidEmitter(emitter))
    {
        Emit(emitter, m_Emitters.at(emitter).BurstCount);
    }
}

// ===== 毎フレーム =====

void ParticleManager::Update(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) return;

    for (auto& [emitterId, emitter] : m_Emitters)
    {
        if (!emitter.IsRegistered || !emitter.IsEmissionEnabled)
        {
            continue;
        }

        const ParticleEmitterSettings& settings = emitter.Settings;
        if (settings.SpawnInterval <= kEpsilon || settings.SpawnCountMax <= 0)
        {
            continue;
        }

        emitter.SpawnAccumulator += deltaTime;
        int safety = 0;
        while (emitter.SpawnAccumulator >= settings.SpawnInterval && safety < kMaxSpawnStepsPerFrame)
        {
            emitter.SpawnAccumulator -= settings.SpawnInterval;
            Emit(emitterId, static_cast<std::size_t>(RandomInt(settings.SpawnCountMin, settings.SpawnCountMax)));
            ++safety;
        }
        if (safety == kMaxSpawnStepsPerFrame)
        {
            emitter.SpawnAccumulator = 0.0f;
        }
    }

    for (auto& [emitterId, emitter] : m_Emitters)
    {
        const ParticleEmitterSettings& settings = emitter.Settings;
        std::vector<Particle>& particles = emitter.Particles;
        for (std::size_t i = 0; i < particles.size();)
        {
            Particle& particle = particles[i];
            float particleDeltaTime = deltaTime;
            if (particle.SpawnDelay > 0.0f)
            {
                const float elapsed = std::min(particle.SpawnDelay, particleDeltaTime);
                particle.SpawnDelay -= elapsed;
                particleDeltaTime -= elapsed;
                if (particle.SpawnDelay > 0.0f)
                {
                    ++i;
                    continue;
                }
            }
            particle.Age += particleDeltaTime;
            if (particle.Age >= particle.LifeTime)
            {
                particle = std::move(particles.back());
                particles.pop_back();
                continue;
            }

            particle.Velocity.y -= settings.Gravity * particleDeltaTime;
            if (settings.Drag > 0.0f)
            {
                particle.Velocity *= std::exp(-settings.Drag * particleDeltaTime);
            }
            particle.Position += particle.Velocity * particleDeltaTime;
            // 地面の起伏に沿わせる。地面の外では高さを変えずに進む。
            if (settings.IsGroundFollowEnabled && m_GroundHeightQuery && !emitter.AttachmentTransform)
            {
                if (const std::optional<float> ground = m_GroundHeightQuery(particle.Position.x, particle.Position.z, particle.GroundNormal))
                {
                    particle.Position.y = *ground + particle.GroundOffset;
                }
            }
            particle.Rotation += particle.RotationSpeed * particleDeltaTime;
            ++i;
        }
    }
    std::erase_if(m_Emitters,
                  [](const std::pair<const EmitterId, Emitter>& entry) { return !entry.second.IsRegistered && entry.second.Particles.empty(); });
}

void ParticleManager::Draw(const Vector3& sandTint)
{
    // ----- 描画できるか -----
    if (!m_Shader || !m_VertexBuffer || !m_DrawBuffer) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context) return;

    const Vector3 cameraPosition = renderer->GetCameraPosition();
    const Matrix& view = renderer->GetViewMatrix();

    // ----- 描く順番 -----
    // 半透明が正しく重なるよう、発射元をまたいで全粒子をカメラから遠い順に並べる。
    m_DrawOrder.clear();
    for (const auto& [emitterId, emitter] : m_Emitters)
    {
        if (emitter.Particles.empty() || emitter.Textures.empty()) continue;
        if (emitter.Settings.Facing == ParticleFacing::Mesh && !emitter.Mesh) continue;

        for (const Particle& particle : emitter.Particles)
        {
            // 発生待ちの粒子はまだ見せない。
            if (particle.SpawnDelay > 0.0f) continue;

            // 追従先付きの粒子は局所座標なので、世界の位置に直してから距離を測る。
            const Vector3 worldPosition = emitter.AttachmentTransform
                ? Vector3::Transform(particle.Position, *emitter.AttachmentTransform) : particle.Position;
            m_DrawOrder.push_back({Vector3::DistanceSquared(worldPosition, cameraPosition), &emitter, &particle});
        }
    }
    if (m_DrawOrder.empty()) return;
    std::stable_sort(m_DrawOrder.begin(), m_DrawOrder.end(),
        [](const DrawEntry& a, const DrawEntry& b) { return a.DistanceSquared > b.DistanceSquared; });

    // ----- 描画状態 -----
    // 深度は読み取り専用。呼び出し元の描画状態と描画先は、抜けるときに backup が戻す。
    const DrawStateBackup backup(context);
    // 板は裏側からも見えるので、面を捨てない。
    renderer->SetCullMode(D3D11_CULL_NONE);
    renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
    // 深度を読み取り専用で結び直し、同じ深度を柔らかい縁の画像としても読む。描画先が通常の深度のときだけ行う。
    ID3D11ShaderResourceView* depthResource = renderer->GetDepthShaderResource();
    m_IsDepthReadable = depthResource && renderer->GetReadOnlyDepthTarget() && backup.DepthTarget.Get() == renderer->GetDepthTarget();
    if (m_IsDepthReadable)
    {
        ID3D11RenderTargetView* targetView = backup.Target.Get();
        context->OMSetRenderTargets(1, &targetView, renderer->GetReadOnlyDepthTarget());
        context->PSSetShaderResources(ShaderSlots::kParticleDepth, 1, &depthResource);
    }
    // Shader が深度の値を距離へ戻すための係数。
    const Matrix& projection = renderer->GetProjectionMatrix();
    m_FrameConstants = {};
    m_FrameConstants.ProjectionZScale = projection._33;
    m_FrameConstants.ProjectionZOffset = projection._43;
    m_BatchState = {};
    m_BatchVertices.clear();

    // ----- 遠い粒子から -----
    // 同じ描画状態の板が続く間は積んでおき、状態が変わるか満杯になったときに一回で描く。
    for (const DrawEntry& entry : m_DrawOrder)
    {
        DrawParticle(*entry.Source, *entry.Target, cameraPosition, view, sandTint);
    }

    // ----- 後始末 -----
    FlushBatch();
    // 次の描画が深度へ書き込めるよう、画像としての結びを外す。
    if (m_IsDepthReadable)
    {
        ID3D11ShaderResourceView* nullResource = nullptr;
        context->PSSetShaderResources(ShaderSlots::kParticleDepth, 1, &nullResource);
    }
}

void ParticleManager::DrawParticle(const Emitter& emitter, const Particle& particle, const Vector3& cameraPosition,
    const Matrix& view, const Vector3& sandTint)
{
    const ParticleEmitterSettings& settings = emitter.Settings;
    // 連番なら寿命の進度で画像を選び、そうでなければ発生時に決めた画像を使う。
    const float progress = MathUtil::Clamp01(particle.Age / particle.LifeTime);
    const std::size_t textureIndex = settings.IsTextureSequenceEnabled
        ? static_cast<std::size_t>(FrameAtProgress(progress, static_cast<int>(emitter.Textures.size()), true))
        : particle.TextureIndex;
    const std::shared_ptr<const Texture>& texture = emitter.Textures[std::min(textureIndex, emitter.Textures.size() - 1)];
    if (!texture || !texture->IsLoaded()) return;

    ParticleLook look = CalculateLook(particle, settings, progress);
    if (settings.IsSandTintEnabled)
    {
        look.Tint.x *= sandTint.x;
        look.Tint.y *= sandTint.y;
        look.Tint.z *= sandTint.z;
    }
    // この組が前の粒子と同じなら、同じ描画にまとめられる。
    BatchState state{texture.get(), settings.IsAdditive, look.IsWrapped, settings.SoftDistance, look.IsEroded};
#if defined(_DEBUG)
    // 共通の発射元を使っていても、選んだエフェクトだけ色を変える。
    state.IsDebugGreen = IsEffectDebugGreen(emitter.DebugEffectName);
#endif
    // 動く物に付いた発生源は、その物の変換を最後にかける。
    const Matrix attachment = emitter.AttachmentTransform.value_or(Matrix::Identity);

    if (settings.Facing == ParticleFacing::Mesh)
    {
        // 描く順番を守るため、先に積んだ板を描いてからモデルを描く。
        // モデルは自身の大きさに軸ごとの倍率をかけ、回転は発射時の向きの Y 軸まわりに加える。
        FlushBatch();
        ApplyDrawState(state, look.Tint, look.UvScroll);
        const Matrix world = Matrix::CreateScale(look.Axes) * Matrix::CreateRotationY(particle.Rotation) *
            Matrix::CreateFromQuaternion(particle.Orientation) * Matrix::CreateTranslation(particle.Position) * attachment;
        emitter.Mesh->DrawGeometry(world);
        return;
    }

    const AtlasCell cell = CalculateAtlasCell(particle, settings, *texture, progress, look.UvScroll);
    const PlaneFrames planes = BuildPlaneFrames(particle, settings, attachment, cameraPosition, view);
    // 状態が変わるか頂点の入れ物が足りなくなるときは、ここまでを描いて新しくまとめ始める。
    if (state != m_BatchState || m_BatchVertices.size() + kVerticesPerQuad * planes.Count > kMaxBatchQuads * kVerticesPerQuad)
    {
        FlushBatch();
        m_BatchState = state;
    }
    AppendPlaneQuads(m_BatchVertices, planes, look, cell, particle.Rotation);
}

// ===== 終了 =====

void ParticleManager::ClearEmitter(EmitterId emitter)
{
    std::map<EmitterId, Emitter>::iterator it = m_Emitters.find(emitter);
    if (it == m_Emitters.end())
    {
        return;
    }
    // 容量ごと手放す。常駐する発射元が、過去の最大数ぶんの領域を持ち続けないようにする。
    std::vector<Particle>().swap(it->second.Particles);
    it->second.SpawnAccumulator = 0.0f;
    if (!it->second.IsRegistered)
    {
        m_Emitters.erase(it);
    }
}

void ParticleManager::UnregisterEmitter(EmitterId emitter)
{
    std::map<EmitterId, Emitter>::iterator it = m_Emitters.find(emitter);
    if (it == m_Emitters.end())
    {
        return;
    }
    it->second.IsEmissionEnabled = false;
    it->second.IsRegistered = false;
    if (it->second.Particles.empty())
    {
        m_Emitters.erase(it);
    }
}

void ParticleManager::Clear()
{
    m_Emitters.clear();
}

void ParticleManager::Shutdown()
{
    Clear();
    m_GroundHeightQuery = nullptr;
#if defined(_DEBUG)
    m_DebugGreenEffects.clear();
#endif
    m_Shader.reset();
    m_VertexBuffer.Reset();
    m_DrawBuffer.Reset();
    m_BatchVertices.clear();
}

// ===== 細部 =====

// 発射元の数値を補正し、素材を読み込んで outEmitter の設定・素材を埋める。位置や再生状態には触れない。
bool ParticleManager::PrepareEmitter(const ParticleEmitterData& data, Emitter& outEmitter, std::string& error)
{
    error.clear();
    const std::vector<std::string>& texturePaths = data.TexturePaths;
    const ParticleEmitterSettings& settings = data.Settings;
    if (texturePaths.empty())
    {
        error = "Particle emitter requires a texture.";
        return false;
    }
    if ((settings.Facing == ParticleFacing::Mesh) == data.MeshPath.empty())
    {
        error = "Particle mesh is required only when facing is mesh.";
        return false;
    }
    Emitter emitter;
    emitter.DefinitionName = data.Name;
    emitter.BurstCount = data.BurstCount;
    emitter.Settings = settings;
    ParticleEmitterSettings& normalized = emitter.Settings;
    normalized.AtlasColumns = std::max(settings.AtlasColumns, 1);
    normalized.AtlasRows = std::max(settings.AtlasRows, 1);
    const long long atlasFrames = static_cast<long long>(normalized.AtlasColumns) * normalized.AtlasRows;
    if (atlasFrames > INT_MAX)
    {
        error = "Particle atlas has too many frames.";
        return false;
    }
    normalized.AtlasFrameStart = std::clamp(settings.AtlasFrameStart, 0, static_cast<int>(atlasFrames) - 1);
    normalized.AtlasPaddingPixels = std::max(settings.AtlasPaddingPixels, 0);
    normalized.FrameCount = std::clamp(settings.FrameCount, 1, static_cast<int>(atlasFrames) - normalized.AtlasFrameStart);
    normalized.MaxParticles = std::max<std::size_t>(settings.MaxParticles, 1);
    normalized.SpawnInterval = std::max(settings.SpawnInterval, 0.0f);
    normalized.SpawnCountMin = std::max(settings.SpawnCountMin, 0);
    normalized.SpawnCountMax = std::max(settings.SpawnCountMax, normalized.SpawnCountMin);
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    for (const std::string& path : texturePaths)
    {
        std::shared_ptr<const Texture> texture = resources->LoadTexture(path, error, TextureSamplingMode::ColorSRGB);
        if (!texture) return false;

        emitter.Textures.push_back(std::move(texture));
    }
    if (!data.MeshPath.empty())
    {
        emitter.Mesh = resources->LoadModel(data.MeshPath, error);
        if (!emitter.Mesh) return false;
    }
    outEmitter = std::move(emitter);
    return true;
}

bool ParticleManager::CreateDrawResources(std::string& error)
{
    if (m_Shader && m_VertexBuffer && m_DrawBuffer) return true;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    ID3D11Device* device = renderer ? renderer->GetDevice() : nullptr;
    if (!device || !resources)
    {
        error = "Renderer and ResourceManager must be ready for particles.";
        return false;
    }
    std::shared_ptr<const Shader> shader = resources->LoadShader("shader/ParticleEffectVS.cso", "shader/ParticleEffectPS.cso", error);
    if (!shader) return false;

    D3D11_BUFFER_DESC vertexDesc{};
    vertexDesc.ByteWidth = static_cast<UINT>(sizeof(Vertex3D) * kMaxBatchQuads * kVerticesPerQuad);
    vertexDesc.Usage = D3D11_USAGE_DYNAMIC;
    vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vertexDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
    if (FAILED(device->CreateBuffer(&vertexDesc, nullptr, vertices.GetAddressOf())))
    {
        error = "Failed to create particle vertex buffer.";
        return false;
    }
    static_assert(sizeof(DrawConstants) == 48);
    static_assert(offsetof(DrawConstants, DebugGreenEnabled) == 40);
    D3D11_BUFFER_DESC constantDesc{};
    constantDesc.ByteWidth = sizeof(DrawConstants);
    constantDesc.Usage = D3D11_USAGE_DYNAMIC;
    constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    constantDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants;
    if (FAILED(device->CreateBuffer(&constantDesc, nullptr, constants.GetAddressOf())))
    {
        error = "Failed to create particle constant buffer.";
        return false;
    }
    // 全て作成できてから置き換える。
    m_Shader = std::move(shader);
    m_VertexBuffer = std::move(vertices);
    m_DrawBuffer = std::move(constants);
    m_BatchVertices.reserve(kMaxBatchQuads * kVerticesPerQuad);
    return true;
}

bool ParticleManager::IsValidEmitter(EmitterId emitter) const
{
    const std::map<EmitterId, Emitter>::const_iterator it = m_Emitters.find(emitter);
    return it != m_Emitters.end() && it->second.IsRegistered;
}

void ParticleManager::SpawnParticle(Emitter& emitter)
{
    if (emitter.Particles.size() >= emitter.Settings.MaxParticles)
    {
        return;
    }

    const ParticleEmitterSettings& settings = emitter.Settings;
    Particle particle;
    const float angle = RandomFloat(0.0f, DirectX::XM_2PI);
    const float radius = RandomFloat(settings.SpawnRadiusMin, settings.SpawnRadiusMax);
    // 出現範囲と初速度は発射元の向きで回す。発射後は世界（追従時は追従先）に残る。
    const Vector3 offset(std::cos(angle) * radius, RandomFloat(settings.SpawnHeightMin, settings.SpawnHeightMax), std::sin(angle) * radius);
    particle.Position = emitter.Position + Vector3::Transform(offset, emitter.Rotation);
    if (settings.IsGroundFollowEnabled && m_GroundHeightQuery && !emitter.AttachmentTransform)
    {
        // 発射元の高さではなく、出現位置の地面から spawnHeight だけ上に出す。
        particle.GroundOffset = offset.y;
        if (const std::optional<float> ground = m_GroundHeightQuery(particle.Position.x, particle.Position.z, particle.GroundNormal))
        {
            particle.Position.y = *ground + particle.GroundOffset;
        }
    }
    particle.SpawnDelay = RandomFloat(settings.SpawnDelayMin, settings.SpawnDelayMax);
    particle.Velocity = Vector3::Transform(GenerateVelocity(settings), emitter.Rotation) + emitter.Velocity * settings.InheritVelocity;
    particle.Orientation = emitter.Rotation;
    particle.LifeTime = std::max(RandomFloat(settings.LifeTimeMin, settings.LifeTimeMax), kEpsilon);
    particle.StartScale = RandomFloat(settings.StartScaleMin, settings.StartScaleMax);
    particle.EndScale = RandomFloat(settings.EndScaleMin, settings.EndScaleMax);
    particle.StartColor = settings.StartColor;
    particle.EndColor = settings.EndColor;
    particle.Rotation = RandomFloat(settings.RotationMin, settings.RotationMax);
    particle.RotationSpeed = RandomFloat(settings.RotationSpeedMin, settings.RotationSpeedMax);
    particle.FrameOffset = RandomFloat(settings.FrameOffsetMin, settings.FrameOffsetMax);
    if (settings.IsAtlasFrameRandom)
    {
        particle.AtlasFrame = RandomInt(0, settings.FrameCount - 1);
    }
    if (settings.IsAtlasRowRandom)
    {
        particle.AtlasRow = RandomInt(0, settings.AtlasRows - 1);
    }
    particle.TextureIndex = static_cast<std::size_t>(RandomInt(0, static_cast<int>(emitter.Textures.size()) - 1));
    emitter.Particles.emplace_back(std::move(particle));
}

Vector3 ParticleManager::GenerateVelocity(const ParticleEmitterSettings& settings)
{
    if (settings.VelocityDistribution == ParticleVelocityMode::AxisRange)
    {
        return Vector3(RandomFloat(settings.VelocityMin.x, settings.VelocityMax.x),
                       RandomFloat(settings.VelocityMin.y, settings.VelocityMax.y),
                       RandomFloat(settings.VelocityMin.z, settings.VelocityMax.z));
    }

    Vector3 direction;
    for (;;)
    {
        direction = Vector3(RandomFloat(-1.0f, 1.0f), RandomFloat(-1.0f, 1.0f), RandomFloat(-1.0f, 1.0f));
        if (direction.LengthSquared() > kEpsilon && direction.LengthSquared() <= 1.0f)
        {
            break;
        }
    }
    if (settings.VelocityDistribution == ParticleVelocityMode::Hemisphere)
    {
        direction.y = std::abs(direction.y);
    }
    direction.Normalize();
    const float speed = RandomFloat(settings.SpeedMin, settings.SpeedMax);
    return direction * speed;
}

float ParticleManager::RandomFloat(float minValue, float maxValue)
{
    if (minValue > maxValue)
    {
        std::swap(minValue, maxValue);
    }
    std::uniform_real_distribution<float> distribution(minValue, maxValue);
    return distribution(m_Random);
}

int ParticleManager::RandomInt(int minValue, int maxValue)
{
    if (minValue > maxValue)
    {
        std::swap(minValue, maxValue);
    }
    std::uniform_int_distribution<int> distribution(minValue, maxValue);
    return distribution(m_Random);
}

// 積んだ板を、今の状態で一回の描画として送る。頂点はワールド座標で積んでいる。
void ParticleManager::FlushBatch()
{
    if (m_BatchVertices.empty() || !m_BatchState.BatchTexture)
    {
        m_BatchVertices.clear();
        return;
    }
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11DeviceContext* context = renderer ? renderer->GetContext() : nullptr;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (context && SUCCEEDED(context->Map(m_VertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        std::memcpy(mapped.pData, m_BatchVertices.data(), sizeof(Vertex3D) * m_BatchVertices.size());
        context->Unmap(m_VertexBuffer.Get(), 0);
        // 色と UV は頂点に入れてあるので、ここでは白とずれ無しで描く。
        ApplyDrawState(m_BatchState, Color(1.0f, 1.0f, 1.0f, 1.0f), Vector2::Zero);
        renderer->SetWorldMatrix(Matrix::Identity);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* buffer = m_VertexBuffer.Get();
        constexpr UINT kStride = sizeof(Vertex3D), kOffset = 0;
        context->IASetVertexBuffers(0, 1, &buffer, &kStride, &kOffset);
        renderer->Draw(static_cast<UINT>(m_BatchVertices.size()));
    }
    m_BatchVertices.clear();
}

// 混色・画像の貼り方・定数・Shader・画像を結ぶ。板のまとめ描きとモデルの両方で使う。
void ParticleManager::ApplyDrawState(const BatchState& state, const Color& tint, const Vector2& uvOffset)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11DeviceContext* context = renderer ? renderer->GetContext() : nullptr;
    if (!context || !m_DrawBuffer || !state.BatchTexture) return;

    renderer->SetBlendMode(state.IsAdditive ? Renderer::BlendMode::IsAdditive : Renderer::BlendMode::Alpha);
    renderer->SetTextureAddressMode(state.IsWrapped ? Renderer::TextureAddressMode::Wrap : Renderer::TextureAddressMode::Clamp);
    DrawConstants constants = m_FrameConstants;
    constants.Tint = tint;
    constants.UvOffset = uvOffset;
    // 深度を読めない描画先では柔らかい縁を使わない。
    constants.SoftDistance = m_IsDepthReadable ? state.SoftDistance : 0.0f;
    constants.ErosionEnabled = state.IsEroded ? 1.0f : 0.0f;
#if defined(_DEBUG)
    constants.DebugGreenEnabled = state.IsDebugGreen ? 1.0f : 0.0f;
#endif
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(m_DrawBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        std::memcpy(mapped.pData, &constants, sizeof(constants));
        context->Unmap(m_DrawBuffer.Get(), 0);
    }
    ID3D11Buffer* buffer = m_DrawBuffer.Get();
    context->VSSetConstantBuffers(ShaderSlots::kParticleDraw, 1, &buffer);
    context->PSSetConstantBuffers(ShaderSlots::kParticleDraw, 1, &buffer);
    m_Shader->SetGpu();
    state.BatchTexture->SetGpu(ShaderSlots::DiffuseTexture);
}

std::size_t ParticleManager::GetAliveParticleCount(EmitterId emitter) const
{
    const std::map<EmitterId, Emitter>::const_iterator it = m_Emitters.find(emitter);
    if (it != m_Emitters.end())
    {
        return it->second.Particles.size();
    }
    return 0;
}

std::size_t ParticleManager::GetAliveParticleCount() const
{
    std::size_t count = 0;
    for (const auto& [id, emitter] : m_Emitters)
    {
        count += emitter.Particles.size();
    }
    return count;
}
