#include "Graphics/Animation/FootIK.h"

#include <algorithm>
#include <cmath>

#include "Graphics/Animation/Skeleton.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kEpsilon = 1.0e-6f;
    constexpr float kMaxKneePoleAngle = DirectX::XMConvertToRadians(35.0f);
    // 腰を下げるときは脚を伸びきる手前で止め、膝に少し曲がりを残す。伸びきると IK の上限で膝が跳ねる。
    constexpr float kPelvisReachRatio = 0.98f;

    Vector3 NormalizeOr(const Vector3& value, const Vector3& fallback)
    {
        if (value.LengthSquared() <= kEpsilon)
        {
            return fallback;
        }
        Vector3 normalized = value;
        normalized.Normalize();
        return normalized;
    }
}

// ===== 準備 =====

bool FootIK::Initialize(const Skeleton& skeleton, const RigDefinition& rig, const Settings& settings)
{
    if (!settings.IsValid() || !std::isfinite(rig.ToesUpAxisLocal.x) || !std::isfinite(rig.ToesUpAxisLocal.y) ||
        !std::isfinite(rig.ToesUpAxisLocal.z) || !std::isfinite(rig.ToesUpAxisLocal.LengthSquared()) ||
        rig.ToesUpAxisLocal.LengthSquared() <= kEpsilon ||
        rig.LeftUpperLeg.empty() || rig.LeftLowerLeg.empty() || rig.LeftFoot.empty() || rig.LeftToes.empty() ||
        rig.RightUpperLeg.empty() || rig.RightLowerLeg.empty() || rig.RightFoot.empty() || rig.RightToes.empty())
    {
        return false;
    }
    for (std::size_t index = 0; index < skeleton.Nodes.size(); ++index)
    {
        if (skeleton.Nodes[index].ParentIndex < -1 ||
            skeleton.Nodes[index].ParentIndex >= static_cast<int>(index))
        {
            return false;
        }
    }
    Leg leftLeg = {
        skeleton.FindNodeIndex(rig.LeftUpperLeg),
        skeleton.FindNodeIndex(rig.LeftLowerLeg),
        skeleton.FindNodeIndex(rig.LeftFoot),
        skeleton.FindNodeIndex(rig.LeftToes),
    };
    Leg rightLeg = {
        skeleton.FindNodeIndex(rig.RightUpperLeg),
        skeleton.FindNodeIndex(rig.RightLowerLeg),
        skeleton.FindNodeIndex(rig.RightFoot),
        skeleton.FindNodeIndex(rig.RightToes),
    };
    if (!IsLegChainValid(skeleton, leftLeg) || !IsLegChainValid(skeleton, rightLeg)) return false;

    for (Leg* leg : {&leftLeg, &rightLeg})
    {
        leg->ForwardAxisLocal = BuildForwardAxisLocal(skeleton, *leg, rig.ToesUpAxisLocal);
        leg->PoleDirectionParentLocal = BuildPoleDirectionParentLocal(skeleton, *leg);
        // 足首を地面に埋めないよう、初期姿勢の Toes 高さを足底の基準にする。
        const Matrix foot = skeleton.Nodes[leg->Foot].Global * skeleton.RootInverse;
        const Matrix toes = skeleton.Nodes[leg->Toes].Global * skeleton.RootInverse;
        leg->FootToSoleHeight = std::max(foot.Translation().y - toes.Translation().y, 0.0f);
    }
    // 必須の接続と全設定を確認してから、実際の状態をまとめて更新する。
    m_Settings = settings;
    m_ToesUpAxisLocal = rig.ToesUpAxisLocal;
    m_LeftLeg = leftLeg;
    m_RightLeg = rightLeg;
    const int leftParent = skeleton.Nodes[leftLeg.UpperLeg].ParentIndex;
    m_PelvisIndex = (leftParent == skeleton.Nodes[rightLeg.UpperLeg].ParentIndex) ? leftParent : -1;
    m_PelvisDrop = 0.0f;
    m_IsInitialized = true;
    return true;
}

bool FootIK::IsLegChainValid(const Skeleton& skeleton, const Leg& leg)
{
    return leg.UpperLeg >= 0 && leg.LowerLeg >= 0 && leg.Foot >= 0 && leg.Toes >= 0 &&
        static_cast<std::size_t>(leg.UpperLeg) < skeleton.Nodes.size() &&
        static_cast<std::size_t>(leg.LowerLeg) < skeleton.Nodes.size() &&
        static_cast<std::size_t>(leg.Foot) < skeleton.Nodes.size() &&
        static_cast<std::size_t>(leg.Toes) < skeleton.Nodes.size() &&
        skeleton.Nodes[leg.LowerLeg].ParentIndex == leg.UpperLeg &&
        skeleton.Nodes[leg.Foot].ParentIndex == leg.LowerLeg &&
        skeleton.Nodes[leg.Toes].ParentIndex == leg.Foot;
}

// ===== 毎フレーム =====

void FootIK::Apply(
    const Skeleton& skeleton,
    std::vector<Matrix>& localPose,
    const Matrix& actorWorld,
    const StageCollisionData& collision,
    float deltaTime,
    float animationContactRange,
    DebugLegs* debugLegs)
{
    if (debugLegs)
    {
        *debugLegs = {};
    }
    if (!m_IsInitialized || localPose.size() != skeleton.Nodes.size())
    {
        return;
    }

    std::vector<Matrix> modelGlobals = BuildModelGlobals(skeleton, localPose);
    const Matrix actorInverse = actorWorld.Invert();
    // アニメーション側は各範囲を個別に広げる。0 は共通設定のまま。
    const float contactRange = std::max(m_Settings.ContactRange, std::max(animationContactRange, 0.0f));
    // 接地面は腰を下げる前のアニメーション姿勢で一度だけ探し、腰と両脚の補正で共用する。
    const std::array<const Leg*, 2> legs = {&m_LeftLeg, &m_RightLeg};
    std::array<std::optional<EnvironmentSurfaceQuery::SurfaceHit>, 2> surfaces;
    for (std::size_t i = 0; i < legs.size(); ++i)
    {
        const Vector3 sampleWorldPosition = Vector3::Transform(GetSamplePosition(modelGlobals, *legs[i]), actorWorld);
        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (FindContactSurface(collision, sampleWorldPosition, contactRange, surface,
            debugLegs ? &(*debugLegs)[i] : nullptr))
        {
            surfaces[i] = surface;
        }
    }
    const bool isPelvisLowered = LowerPelvisToReach(skeleton, modelGlobals, actorWorld, actorInverse, surfaces, deltaTime);
    std::array<bool, 2> isChanged{};
    for (std::size_t i = 0; i < legs.size(); ++i)
    {
        isChanged[i] = surfaces[i].has_value() &&
            ApplyLeg(skeleton, modelGlobals, actorWorld, actorInverse, *legs[i], *surfaces[i]);
    }
    if (debugLegs)
    {
        // 両脚の補正が終わった最終姿勢を記録する。
        for (std::size_t i = 0; i < legs.size(); ++i)
        {
            (*debugLegs)[i].CorrectedPoint = Vector3::Transform(GetSamplePosition(modelGlobals, *legs[i]), actorWorld);
            (*debugLegs)[i].IsApplied = isChanged[i];
        }
    }
    if (!isPelvisLowered && !isChanged[0] && !isChanged[1])
    {
        return;
    }

    WriteLocalPoseFromModelGlobals(skeleton, modelGlobals, localPose);
}

// ===== 細部 =====

// ----- 足ごとの手順（Apply の呼び出し順） -----

Vector3 FootIK::GetSamplePosition(const std::vector<Matrix>& modelGlobals, const Leg& leg) const
{
    // 地面検索は Foot の真下。Toes は足裏の向きを合わせるために使う。
    const Vector3 footPosition = modelGlobals[leg.Foot].Translation();
    return footPosition - Vector3::Up * leg.FootToSoleHeight;
}

bool FootIK::FindContactSurface(
    const StageCollisionData& collision,
    const Vector3& sampleWorldPosition,
    float contactRange,
    EnvironmentSurfaceQuery::SurfaceHit& outSurface,
    DebugLeg* debugLeg) const
{
    // 補正の対象になるのは「地面 + SoleOffset + ContactRange」以下の判定点だけなので、探す下限も同じ高さにする。
    const float minY = sampleWorldPosition.y - std::max(contactRange + m_Settings.SoleOffset, 0.0f);
    const float maxY = sampleWorldPosition.y + std::max(m_Settings.SearchUp, 0.0f);
    const bool isSurfacePresent = EnvironmentSurfaceQuery::CastDown(collision, sampleWorldPosition, maxY, minY, outSurface);

    // 判定に使った範囲と結果を記録する。面があっても高さの条件で補正しない場合がある。
    if (debugLeg)
    {
        debugLeg->IsActive = true;
        debugLeg->SamplePoint = sampleWorldPosition;
        debugLeg->ProbeStart = Vector3(sampleWorldPosition.x, maxY, sampleWorldPosition.z);
        debugLeg->ProbeEnd = Vector3(sampleWorldPosition.x, minY, sampleWorldPosition.z);
        debugLeg->IsSurfacePresent = isSurfacePresent;
        if (isSurfacePresent)
        {
            debugLeg->SurfacePoint = outSurface.Position;
            debugLeg->SurfaceNormal = outSurface.Normal;
        }
    }
    if (!isSurfacePresent)
    {
        return false;
    }

    // 遊脚は引き下げず、走行中のアニメーションを保つ。
    const float contactHeight = outSurface.Height + m_Settings.SoleOffset;
    const float maximumHeight = contactHeight + std::max(contactRange, 0.0f);
    if (sampleWorldPosition.y > maximumHeight)
    {
        return false;
    }
    return true;
}

Vector3 FootIK::GetFootTarget(
    const std::vector<Matrix>& modelGlobals,
    const Matrix& actorWorld,
    const Matrix& actorInverse,
    const Leg& leg,
    const EnvironmentSurfaceQuery::SurfaceHit& surface) const
{
    // 接地判定点を面の高さへ移す量を、足首の目標位置へ反映する。
    const Vector3 samplePosition = GetSamplePosition(modelGlobals, leg);
    const Vector3 sampleWorldPosition = Vector3::Transform(samplePosition, actorWorld);
    const Vector3 targetSamplePosition = Vector3::Transform(
        Vector3(sampleWorldPosition.x, surface.Height + m_Settings.SoleOffset, sampleWorldPosition.z),
        actorInverse);
    const float positionWeight = std::clamp(m_Settings.PositionWeight, 0.0f, 1.0f);
    return modelGlobals[leg.Foot].Translation() + (targetSamplePosition - samplePosition) * positionWeight;
}

bool FootIK::LowerPelvisToReach(
    const Skeleton& skeleton,
    std::vector<Matrix>& modelGlobals,
    const Matrix& actorWorld,
    const Matrix& actorInverse,
    const std::array<std::optional<EnvironmentSurfaceQuery::SurfaceHit>, 2>& surfaces,
    float deltaTime)
{
    // 上限はワールドの長さなので、モデル空間の上方向の拡縮で換算する。
    const float worldPerModel = Vector3::TransformNormal(Vector3::Up, actorWorld).Length();
    if (m_PelvisIndex < 0 || m_Settings.MaxPelvisDrop <= 0.0f || worldPerModel <= kEpsilon)
    {
        m_PelvisDrop = 0.0f;
        return false;
    }

    const std::array<const Leg*, 2> legs = {&m_LeftLeg, &m_RightLeg};
    float targetDrop = 0.0f;
    for (std::size_t i = 0; i < legs.size(); ++i)
    {
        if (!surfaces[i]) continue;

        // ApplyLeg と同じ目標を使い、脚を伸ばしても届かない高さの差だけを腰で補う。
        const Leg& leg = *legs[i];
        const Vector3 footPosition = modelGlobals[leg.Foot].Translation();
        const Vector3 kneePosition = modelGlobals[leg.LowerLeg].Translation();
        const Vector3 upperPosition = modelGlobals[leg.UpperLeg].Translation();
        const Vector3 offset = GetFootTarget(modelGlobals, actorWorld, actorInverse, leg, *surfaces[i]) - upperPosition;
        const float reach = ((kneePosition - upperPosition).Length() + (footPosition - kneePosition).Length()) * kPelvisReachRatio;
        const float horizontalSquared = offset.x * offset.x + offset.z * offset.z;
        // 横に離れすぎた足は、腰を下げても届かないので脚の伸びきりに任せる。
        if (reach <= kEpsilon || horizontalSquared >= reach * reach) continue;

        const float lowestReachableY = -std::sqrt(reach * reach - horizontalSquared);
        targetDrop = std::max(targetDrop, lowestReachableY - offset.y);
    }
    // 目標が急に変わっても体が跳ねないよう、腰の高さは時間をかけて追わせる。
    const float targetWorldDrop = std::min(targetDrop * worldPerModel, m_Settings.MaxPelvisDrop);
    const float rate = m_Settings.PelvisDropRatePerSecond;
    const float blend = (rate > 0.0f) ? 1.0f - std::exp(-rate * std::max(deltaTime, 0.0f)) : 1.0f;
    m_PelvisDrop += (targetWorldDrop - m_PelvisDrop) * blend;
    const float drop = m_PelvisDrop / worldPerModel;
    if (drop <= kEpsilon) return false;

    // 腰の子（上半身と両脚）をまとめて下げる。脚はこの後の ApplyLeg で面へ合わせ直す。
    for (std::size_t index = 0; index < modelGlobals.size(); ++index)
    {
        if (!IsInSubtree(skeleton, static_cast<int>(index), m_PelvisIndex)) continue;

        Matrix& global = modelGlobals[index];
        global.Translation(global.Translation() + Vector3::Down * drop);
    }
    return true;
}

bool FootIK::ApplyLeg(
    const Skeleton& skeleton,
    std::vector<Matrix>& modelGlobals,
    const Matrix& actorWorld,
    const Matrix& actorInverse,
    const Leg& leg,
    const EnvironmentSurfaceQuery::SurfaceHit& surface) const
{
    const float positionWeight = std::clamp(m_Settings.PositionWeight, 0.0f, 1.0f);
    if (!SolveLegToFootTarget(skeleton, modelGlobals, leg, GetFootTarget(modelGlobals, actorWorld, actorInverse, leg, surface)))
    {
        return false;
    }

    // 足裏の向きを合わせた後、回転で生じた接地位置のずれを補正する。
    const float rotationWeight = std::clamp(m_Settings.RotationWeight, 0.0f, 1.0f);
    if (rotationWeight <= 0.0f)
    {
        return true;
    }

    const Vector3 surfaceNormal = NormalizeOr(
        Vector3::TransformNormal(surface.Normal, actorInverse),
        Vector3::Up);
    AlignFootToSurface(skeleton, modelGlobals, leg, surfaceNormal, rotationWeight);
    CorrectFootContactAfterRotation(
        skeleton,
        modelGlobals,
        actorWorld,
        actorInverse,
        surface,
        leg,
        positionWeight,
        rotationWeight);

    return true;
}

bool FootIK::SolveLegToFootTarget(
    const Skeleton& skeleton,
    std::vector<Matrix>& modelGlobals,
    const Leg& leg,
    const Vector3& desiredFootPosition) const
{
    const Vector3 upperPosition = modelGlobals[leg.UpperLeg].Translation();
    const Vector3 kneePosition = modelGlobals[leg.LowerLeg].Translation();
    const Vector3 currentFootPosition = modelGlobals[leg.Foot].Translation();
    const Vector3 upperToKnee = kneePosition - upperPosition;
    const Vector3 kneeToFoot = currentFootPosition - kneePosition;
    const float upperLength = upperToKnee.Length();
    const float lowerLength = kneeToFoot.Length();
    if (upperLength <= kEpsilon || lowerLength <= kEpsilon)
    {
        return false;
    }

    Vector3 upperToTarget = desiredFootPosition - upperPosition;
    float targetLength = upperToTarget.Length();
    const Vector3 targetDirection = NormalizeOr(
        upperToTarget,
        NormalizeOr(upperToKnee, Vector3::Up));
    const float minimumReach = std::abs(upperLength - lowerLength) + kEpsilon;
    const float maximumReach = std::max(
        minimumReach,
        upperLength + lowerLength - kEpsilon);
    targetLength = std::clamp(targetLength, minimumReach, maximumReach);
    const Vector3 constrainedTarget = upperPosition + targetDirection * targetLength;

    // 膝の向きをバインド姿勢の基準から制限し、左右の脚の過剰なねじれを防ぐ。
    const int upperParentIndex = skeleton.Nodes[leg.UpperLeg].ParentIndex;
    const Matrix upperParentGlobal = (upperParentIndex >= 0)
        ? modelGlobals[upperParentIndex]
        : Matrix::Identity;
    Vector3 preferredPoleDirection = Vector3::TransformNormal(
        leg.PoleDirectionParentLocal,
        upperParentGlobal);
    preferredPoleDirection -=
        targetDirection * preferredPoleDirection.Dot(targetDirection);
    if (preferredPoleDirection.LengthSquared() <= kEpsilon)
    {
        preferredPoleDirection = targetDirection.Cross(Vector3::Up);
        if (preferredPoleDirection.LengthSquared() <= kEpsilon)
        {
            preferredPoleDirection = targetDirection.Cross(Vector3::Right);
        }
    }
    preferredPoleDirection.Normalize();

    Vector3 poleDirection = upperToKnee -
        targetDirection * upperToKnee.Dot(targetDirection);
    poleDirection = NormalizeOr(poleDirection, preferredPoleDirection);
    const float poleDot = std::clamp(
        preferredPoleDirection.Dot(poleDirection),
        -1.0f,
        1.0f);
    const float signedPoleAngle = std::atan2(
        targetDirection.Dot(preferredPoleDirection.Cross(poleDirection)),
        poleDot);
    const float limitedPoleAngle = std::clamp(
        signedPoleAngle,
        -kMaxKneePoleAngle,
        kMaxKneePoleAngle);
    poleDirection = preferredPoleDirection * std::cos(limitedPoleAngle) +
        targetDirection.Cross(preferredPoleDirection) * std::sin(limitedPoleAngle);
    poleDirection.Normalize();

    const float kneeAlongTarget =
        (targetLength * targetLength + upperLength * upperLength - lowerLength * lowerLength) /
        (2.0f * targetLength);
    const float kneeHeight = std::sqrt(std::max(
        upperLength * upperLength - kneeAlongTarget * kneeAlongTarget,
        0.0f));
    const Vector3 desiredKneePosition = upperPosition +
        targetDirection * kneeAlongTarget + poleDirection * kneeHeight;

    RotateSubtree(
        skeleton,
        modelGlobals,
        leg.UpperLeg,
        upperPosition,
        RotationBetween(upperToKnee, desiredKneePosition - upperPosition));

    const Vector3 adjustedKneePosition = modelGlobals[leg.LowerLeg].Translation();
    const Vector3 adjustedFootPosition = modelGlobals[leg.Foot].Translation();
    RotateSubtree(
        skeleton,
        modelGlobals,
        leg.LowerLeg,
        adjustedKneePosition,
        RotationBetween(
            adjustedFootPosition - adjustedKneePosition,
            constrainedTarget - adjustedKneePosition));
    return true;
}

void FootIK::AlignFootToSurface(
    const Skeleton& skeleton,
    std::vector<Matrix>& modelGlobals,
    const Leg& leg,
    const Vector3& surfaceNormal,
    float rotationWeight) const
{
    // Toes の足底方向と地面法線から足首の曲げ角を求める。前方向は初期姿勢を基準に保つ。
    const Vector3 currentUp = NormalizeOr(
        Vector3::TransformNormal(m_ToesUpAxisLocal, modelGlobals[leg.Toes]),
        Vector3::Up);
    const Vector3 desiredUp = NormalizeOr(
        Vector3::Lerp(currentUp, surfaceNormal, rotationWeight),
        currentUp);

    Vector3 currentForward = NormalizeOr(
        Vector3::TransformNormal(leg.ForwardAxisLocal, modelGlobals[leg.Foot]),
        Vector3::Forward);
    currentForward -= currentUp * currentForward.Dot(currentUp);
    currentForward = NormalizeOr(currentForward, Vector3::Forward);
    Vector3 desiredForward = currentForward - desiredUp * currentForward.Dot(desiredUp);
    if (desiredForward.LengthSquared() > kEpsilon)
    {
        desiredForward.Normalize();
    }

    RotateSubtree(
        skeleton,
        modelGlobals,
        leg.Foot,
        modelGlobals[leg.Foot].Translation(),
        RotationBetween(currentUp, desiredUp));

    if (desiredForward.LengthSquared() <= kEpsilon)
    {
        return;
    }

    Vector3 adjustedForward = NormalizeOr(
        Vector3::TransformNormal(leg.ForwardAxisLocal, modelGlobals[leg.Foot]),
        Vector3::Forward);
    adjustedForward -= desiredUp * adjustedForward.Dot(desiredUp);
    adjustedForward = NormalizeOr(adjustedForward, Vector3::Forward);
    if (adjustedForward.LengthSquared() > kEpsilon)
    {
        RotateSubtree(
            skeleton,
            modelGlobals,
            leg.Foot,
            modelGlobals[leg.Foot].Translation(),
            RotationBetween(adjustedForward, desiredForward));
    }
}

void FootIK::CorrectFootContactAfterRotation(
    const Skeleton& skeleton,
    std::vector<Matrix>& modelGlobals,
    const Matrix& actorWorld,
    const Matrix& actorInverse,
    const EnvironmentSurfaceQuery::SurfaceHit& surface,
    const Leg& leg,
    float positionWeight,
    float rotationWeight) const
{
    // 足首の回転で移動した接地判定点を、面との符号付き距離から一度再補正する。
    const Vector3 adjustedSampleWorldPosition = Vector3::Transform(
        GetSamplePosition(modelGlobals, leg),
        actorWorld);
    const Vector3 worldSurfaceNormal = NormalizeOr(surface.Normal, Vector3::Up);
    if (std::abs(worldSurfaceNormal.y) <= kEpsilon)
    {
        return;
    }

    const Vector3 solePoint = adjustedSampleWorldPosition -
        Vector3::Up * m_Settings.SoleOffset;
    const float planeDistance = (solePoint - surface.Position).Dot(worldSurfaceNormal);
    const float verticalCorrection = -planeDistance / worldSurfaceNormal.y;
    if (std::abs(verticalCorrection) <= kEpsilon)
    {
        return;
    }

    const Vector3 correction = Vector3::TransformNormal(
        Vector3::Up * (verticalCorrection * positionWeight),
        actorInverse);
    const Vector3 correctedFootTarget =
        modelGlobals[leg.Foot].Translation() + correction;
    if (!SolveLegToFootTarget(skeleton, modelGlobals, leg, correctedFootTarget))
    {
        return;
    }

    const Vector3 surfaceNormal = NormalizeOr(
        Vector3::TransformNormal(surface.Normal, actorInverse),
        Vector3::Up);
    AlignFootToSurface(skeleton, modelGlobals, leg, surfaceNormal, rotationWeight);
}

// ----- 骨の向きと姿勢の計算 -----

Vector3 FootIK::BuildForwardAxisLocal(
    const Skeleton& skeleton,
    const Leg& leg,
    const Vector3& toesUpAxisLocal)
{
    // バインド姿勢の Foot から Toes への方向を足底面へ投影して前方向を校正する。
    const Matrix bindFoot =
        skeleton.Nodes[leg.Foot].Global * skeleton.RootInverse;
    const Matrix bindToes =
        skeleton.Nodes[leg.Toes].Global * skeleton.RootInverse;
    const Vector3 bindFootPosition = bindFoot.Translation();
    const Vector3 bindToesPosition = bindToes.Translation();
    Vector3 bindForward = NormalizeOr(
        bindToesPosition - bindFootPosition,
        Vector3::Forward);
    const Vector3 bindUp = NormalizeOr(
        Vector3::TransformNormal(toesUpAxisLocal, bindToes),
        Vector3::Up);
    bindForward -= bindUp * bindForward.Dot(bindUp);
    bindForward = NormalizeOr(bindForward, Vector3::Forward);

    return NormalizeOr(
        Vector3::TransformNormal(bindForward, bindFoot.Invert()),
        Vector3::Forward);
}

Vector3 FootIK::BuildPoleDirectionParentLocal(
    const Skeleton& skeleton,
    const Leg& leg)
{
    const Matrix bindUpper =
        skeleton.Nodes[leg.UpperLeg].Global * skeleton.RootInverse;
    const Matrix bindKnee =
        skeleton.Nodes[leg.LowerLeg].Global * skeleton.RootInverse;
    const Matrix bindFoot =
        skeleton.Nodes[leg.Foot].Global * skeleton.RootInverse;
    const Vector3 upperPosition = bindUpper.Translation();
    const Vector3 upperToKnee = bindKnee.Translation() - upperPosition;
    const Vector3 upperToFoot = bindFoot.Translation() - upperPosition;
    const Vector3 legDirection = NormalizeOr(upperToFoot, Vector3::Down);
    Vector3 poleDirection = upperToKnee - legDirection * upperToKnee.Dot(legDirection);
    if (poleDirection.LengthSquared() <= kEpsilon)
    {
        poleDirection = Vector3::Forward - legDirection * Vector3::Forward.Dot(legDirection);
    }
    if (poleDirection.LengthSquared() <= kEpsilon)
    {
        poleDirection = legDirection.Cross(Vector3::Right);
    }
    const int upperParentIndex = skeleton.Nodes[leg.UpperLeg].ParentIndex;
    const Matrix bindParent = (upperParentIndex >= 0)
        ? skeleton.Nodes[upperParentIndex].Global * skeleton.RootInverse
        : Matrix::Identity;
    return NormalizeOr(
        Vector3::TransformNormal(poleDirection, bindParent.Invert()),
        Vector3::Forward);
}

std::vector<Matrix> FootIK::BuildModelGlobals(
    const Skeleton& skeleton,
    const std::vector<Matrix>& localPose)
{
    std::vector<Matrix> skeletonGlobals(localPose.size(), Matrix::Identity);
    for (std::size_t index = 0; index < localPose.size(); ++index)
    {
        const int parentIndex = skeleton.Nodes[index].ParentIndex;
        skeletonGlobals[index] = (parentIndex >= 0)
            ? localPose[index] * skeletonGlobals[parentIndex]
            : localPose[index];
    }

    std::vector<Matrix> modelGlobals(localPose.size(), Matrix::Identity);
    for (std::size_t index = 0; index < skeletonGlobals.size(); ++index)
    {
        modelGlobals[index] = skeletonGlobals[index] * skeleton.RootInverse;
    }
    return modelGlobals;
}

void FootIK::WriteLocalPoseFromModelGlobals(
    const Skeleton& skeleton,
    const std::vector<Matrix>& modelGlobals,
    std::vector<Matrix>& localPose)
{
    const Matrix root = skeleton.RootInverse.Invert();
    std::vector<Matrix> skeletonGlobals(modelGlobals.size(), Matrix::Identity);
    for (std::size_t index = 0; index < modelGlobals.size(); ++index)
    {
        skeletonGlobals[index] = modelGlobals[index] * root;
    }

    for (std::size_t index = 0; index < localPose.size(); ++index)
    {
        const int parentIndex = skeleton.Nodes[index].ParentIndex;
        localPose[index] = (parentIndex >= 0)
            ? skeletonGlobals[index] * skeletonGlobals[parentIndex].Invert()
            : skeletonGlobals[index];
    }
}

Quaternion FootIK::RotationBetween(const Vector3& from, const Vector3& to)
{
    const Vector3 normalizedFrom = NormalizeOr(from, Vector3::Up);
    const Vector3 normalizedTo = NormalizeOr(to, normalizedFrom);
    const float dot = std::clamp(normalizedFrom.Dot(normalizedTo), -1.0f, 1.0f);
    if (dot > 1.0f - kEpsilon)
    {
        return Quaternion::Identity;
    }

    if (dot < -1.0f + kEpsilon)
    {
        Vector3 axis = normalizedFrom.Cross(Vector3::Right);
        if (axis.LengthSquared() <= kEpsilon)
        {
            axis = normalizedFrom.Cross(Vector3::Up);
        }
        axis.Normalize();
        return Quaternion::CreateFromAxisAngle(axis, DirectX::XM_PI);
    }

    Vector3 axis = normalizedFrom.Cross(normalizedTo);
    Quaternion rotation(axis.x, axis.y, axis.z, 1.0f + dot);
    rotation.Normalize();
    return rotation;
}

void FootIK::RotateSubtree(
    const Skeleton& skeleton,
    std::vector<Matrix>& modelGlobals,
    int rootIndex,
    const Vector3& pivot,
    const Quaternion& rotation)
{
    const Matrix rotationMatrix = Matrix::CreateFromQuaternion(rotation);
    for (std::size_t index = 0; index < modelGlobals.size(); ++index)
    {
        if (!IsInSubtree(skeleton, static_cast<int>(index), rootIndex))
        {
            continue;
        }

        Matrix& global = modelGlobals[index];
        const Vector3 position = global.Translation();
        const Vector3 rotatedPosition = pivot +
            Vector3::TransformNormal(position - pivot, rotationMatrix);
        global = global * rotationMatrix;
        global.Translation(rotatedPosition);
    }
}

bool FootIK::IsInSubtree(const Skeleton& skeleton, int nodeIndex, int rootIndex)
{
    for (int current = nodeIndex; current >= 0; current = skeleton.Nodes[current].ParentIndex)
    {
        if (current == rootIndex)
        {
            return true;
        }
    }
    return false;
}
