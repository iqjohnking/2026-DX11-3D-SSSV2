#pragma once

#include "Graphics/Model/MeshRenderer.h"
#include "Graphics/Model/SkinnedModelData.h"
#include "Collision/CollisionGeometry.h"

#include <span>

/// 布の追従・減衰・重力・形状保持の調整値。調整値は所有キャラクターの設定ファイルに置く。
struct SkirtClothSettings
{
    float FollowStrength = 0.0f;
    float Damping = 0.0f;
    float Gravity = 0.0f;
    // 辺の長さを戻す割合。0 は戻さない、1 は一回で全量。
    float EdgeStiffness = 0.0f;
    // アニメーション位置からの最大変位と最大速度。Mobility で縮む。
    float MaxDisplacement = 0.0f;
    float MaxSpeed = 0.0f;
    // 目標位置がこれ以上跳んだら慣性を捨てて目標へ戻す。
    float ResetDistance = 0.0f;
};

/// 骨行列と脚のカプセルを受け取り、スカートの頂点をシミュレーションする。
class SkirtCloth final
{
public:
    bool Initialize(
        const SkinnedMeshData& mesh,
        const Skeleton& skeleton,
        const SkirtClothSettings& settings,
        std::string& error);
    /// 外部から位置や拡縮を編集した時は、次の姿勢へ慣性を持ち越さない。
    void ResetMotion() { m_IsPoseAvailable = false; }
#if defined(_DEBUG)
    /// 編集画面から調整値だけを差し替える。値の範囲は呼び出し側が守る。
    void SetSettings(const SkirtClothSettings& settings) { m_Settings = settings; }
#endif
    /// V2 の転置していない骨行列を借用する。アニメーションと IK の更新後に呼ぶ。
    void Update(
        float deltaTime,
        std::span<const DirectX::SimpleMath::Matrix> boneMatrices,
        const DirectX::SimpleMath::Matrix& actorWorld,
        std::span<const BoundingCapsule> legCapsules = {});
    /// アップロード済みの変形メッシュを借用で返す。次の描画に使える姿勢がなければ nullptr。
    const MeshRenderer* GetRenderMesh() const
    {
        if (m_IsPoseAvailable)
        {
            return &m_RenderMesh;
        }
        return nullptr;
    }

private:
    using Vector3 = DirectX::SimpleMath::Vector3;
    using Matrix = DirectX::SimpleMath::Matrix;

    struct Particle
    {
        std::size_t SourceVertex = 0;
        Vector3 BindPosition = Vector3::Zero;
        // このフレームのアニメーション位置と、描画する位置。
        Vector3 Target = Vector3::Zero;
        Vector3 RenderPosition = Vector3::Zero;
        // 以下は最後の固定刻みの値。PreviousOffset だけは、その一つ前の刻みの目標からのずれ。
        Vector3 Position = Vector3::Zero;
        Vector3 StepTarget = Vector3::Zero;
        Vector3 Velocity = Vector3::Zero;
        Vector3 PreviousOffset = Vector3::Zero;
        // 0 はアニメーションに固定、1 は最大の変形量を許可する。
        float Mobility = 0.0f;
    };

    struct Edge
    {
        std::size_t A = 0;
        std::size_t B = 0;
        float RestLength = 0.0f;
    };

    bool CopySkirtMesh(const SkinnedMeshData& mesh, std::string& error);
    bool BuildParticles(const Skeleton& skeleton, std::string& error);
    bool BuildEdges(std::string& error);
    bool UpdateAnimationTargets(std::span<const Matrix> boneMatrices, const Matrix& actorWorld, bool& isMotionResetRequested);
    void ResetToTargets(std::span<const BoundingCapsule> legCapsules);
    void AdvanceSimulation(float deltaTime, std::span<const BoundingCapsule> legCapsules);
    void MoveStepTargets(float ratio, std::span<const BoundingCapsule> legCapsules);
    void Step(float stepSeconds);
    void UpdateRenderPositions(std::span<const BoundingCapsule> legCapsules);
    /// velocity は、描画位置だけを直すときに nullptr。
    static void PushOutOfLegs(Vector3& position, Vector3* velocity, const Vector3& target, std::span<const BoundingCapsule> legCapsules);
    void UpdateRenderMesh(std::span<const Matrix> boneMatrices, const Matrix& actorInverse);

    SkirtClothSettings m_Settings{};
    MeshRenderer m_RenderMesh;
    std::vector<SkinnedVertex3D> m_SourceVertices;
    // CPU で変形済みのため、出力頂点の GPU スキンウェイトは全て 0 にする。
    std::vector<SkinnedVertex3D> m_OutputVertices;
    std::vector<unsigned int> m_Indices;
    std::vector<std::size_t> m_VertexParticles;
    std::vector<Particle> m_Particles;
    std::vector<Edge> m_Edges;
    // 最後の固定刻みの脚。
    std::vector<BoundingCapsule> m_StepLegCapsules;
    std::size_t m_BoneCount = 0;
    // 最後の固定刻みから現在までの時間。
    float m_Accumulator = 0.0f;
    bool m_IsReady = false;
    bool m_IsPoseAvailable = false;
};
