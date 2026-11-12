#pragma once

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "Collision/EnvironmentSurfaceQuery.h"

#include <SimpleMath.h>

class Skeleton;

class FootIK final
{
public:
    // 実際の IK 判定で使ったワールド座標を描画側へ渡す。
    struct DebugLeg
    {
        bool IsActive = false;
        bool IsSurfacePresent = false;
        bool IsApplied = false;
        DirectX::SimpleMath::Vector3 SamplePoint{};
        DirectX::SimpleMath::Vector3 ProbeStart{};
        DirectX::SimpleMath::Vector3 ProbeEnd{};
        DirectX::SimpleMath::Vector3 SurfacePoint{};
        DirectX::SimpleMath::Vector3 SurfaceNormal{};
        DirectX::SimpleMath::Vector3 CorrectedPoint{};
    };
    using DebugLegs = std::array<DebugLeg, 2>;

    // モデルごとに必須の脚ボーンと、足底の向きを指定する。
    struct RigDefinition
    {
        // キャラクターが指定する脚ボーン名と Toes ローカルの足底上方向。
        std::string LeftUpperLeg;
        std::string LeftLowerLeg;
        std::string LeftFoot;
        std::string LeftToes;
        std::string RightUpperLeg;
        std::string RightLowerLeg;
        std::string RightFoot;
        std::string RightToes;

        DirectX::SimpleMath::Vector3 ToesUpAxisLocal = DirectX::SimpleMath::Vector3::Up;

    };

    // モデルのボーン名に依存しない、接地検索と姿勢補正の設定。
    struct Settings
    {
        // 接地面の検索範囲と姿勢補正の設定。
        // 調整値は各キャラクターの設定ファイルから設定する。既定値は補正なし。
        float SearchUp = 0.0f;          // 接地判定点から上へ地面を探す距離。
        float SearchDown = 0.0f;        // 接地判定点から下へ地面を探す距離。
        float ContactRange = 0.0f;      // 判定点が目標接地高さより高くても、補正を許す高さの差。
        float SoleOffset = 0.0f;        // 地面に加える判定点の目標高さ。実際の靴底との距離ではない。
        float PositionWeight = 0.0f;    // 位置補正の割合。0 は補正なし、1 は全量。脚の長さによる制限は残る。
        float RotationWeight = 0.0f;    // 足裏を地面の法線へ合わせる割合。0 は補正なし、1 は全量。
        float MaxPelvisDrop = 0.0f;     // 伸ばしても届かない足のために腰を下げる最大量（ワールド）。0 は下げない。
        float PelvisDropRatePerSecond = 0.0f; // 腰の高さが目標へ追いつく速さ。0 は毎フレーム目標へそのまま合わせる。

        // 有効範囲。FootIK::Initialize と設定ファイルの読み込みで同じ条件を使う。
        static bool IsValidDistance(float value) { return std::isfinite(value) && value >= 0.0f; }
        static bool IsValidOffset(float value) { return std::isfinite(value); }
        static bool IsValidWeight(float value) { return std::isfinite(value) && value >= 0.0f && value <= 1.0f; }
        bool IsValid() const
        {
            return IsValidDistance(SearchUp) && IsValidDistance(SearchDown) && IsValidDistance(ContactRange) &&
                IsValidOffset(SoleOffset) && IsValidWeight(PositionWeight) && IsValidWeight(RotationWeight) &&
                IsValidDistance(MaxPelvisDrop) && IsValidDistance(PelvisDropRatePerSecond);
        }
    };

    // 失敗時は、それまでの骨格との接続と設定を保持する。
    bool Initialize(const Skeleton& skeleton, const RigDefinition& rig, const Settings& settings);
    bool IsInitialized() const { return m_IsInitialized; }

    // deltaTime は腰の高さを滑らかに追わせるために使う。0 なら今の腰の高さを保つ。
    void Apply(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& localPose,
        const DirectX::SimpleMath::Matrix& actorWorld,
        const StageCollisionData& collision,
        float deltaTime,
        float animationSearchDown = 0.0f,
        float animationContactRange = 0.0f,
        DebugLegs* debugLegs = nullptr);
    // IK を使わないフレーム（空中など）の後は、腰の高さを元から追い直す。
    void ResetPelvisDrop() { m_PelvisDrop = 0.0f; }

private:
    struct Leg
    {
        int UpperLeg = -1;
        int LowerLeg = -1;
        int Foot = -1;
        int Toes = -1;
        // バインド姿勢での足首から足底までの高さ。Toes と同じ足底余白を保つ。
        float FootToSoleHeight = 0.0f;
        DirectX::SimpleMath::Vector3 ForwardAxisLocal = DirectX::SimpleMath::Vector3::Forward;
        DirectX::SimpleMath::Vector3 PoleDirectionParentLocal = DirectX::SimpleMath::Vector3::Forward;
    };

    Settings m_Settings{};
    DirectX::SimpleMath::Vector3 m_ToesUpAxisLocal = DirectX::SimpleMath::Vector3::Up;
    Leg m_LeftLeg{};
    Leg m_RightLeg{};
    // 両脚の共通の親（腰）。左右で親が違うモデルでは -1 にして腰を下げない。
    int m_PelvisIndex = -1;
    // 今の腰の下げ量（ワールド）。目標へ PelvisDropRatePerSecond で近づける。
    float m_PelvisDrop = 0.0f;
    bool m_IsInitialized = false;

    // Foot の真下を判定点にし、足首から足底までの高さを差し引く。
    DirectX::SimpleMath::Vector3 GetSamplePosition(
        const std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        const Leg& leg) const;

    // 初期化とバインドポーズ補正。
    // 脚ボーンのインデックスと親子関係が正しいか検証する。
    static bool IsLegChainValid(const Skeleton& skeleton, const Leg& leg);
    // バインドポーズから足の前方向をローカル座標で求める。
    static DirectX::SimpleMath::Vector3 BuildForwardAxisLocal(
        const Skeleton& skeleton,
        const Leg& leg,
        const DirectX::SimpleMath::Vector3& toesUpAxisLocal);
    // バインドポーズから膝の基準方向を親ボーンのローカル座標で求める。
    static DirectX::SimpleMath::Vector3 BuildPoleDirectionParentLocal(
        const Skeleton& skeleton,
        const Leg& leg);

    // 地面検索と補正を許す高さの条件。デバッグ情報も実際の検索結果から記録する。
    bool FindContactSurface(
        const StageCollisionData& collision,
        const DirectX::SimpleMath::Vector3& sampleWorldPosition,
        float searchDown,
        float contactRange,
        EnvironmentSurfaceQuery::SurfaceHit& outSurface,
        DebugLeg* debugLeg) const;

    // 接地面の高さへ足を合わせるときの、モデル空間の足首の目標位置。
    DirectX::SimpleMath::Vector3 GetFootTarget(
        const std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        const DirectX::SimpleMath::Matrix& actorWorld,
        const DirectX::SimpleMath::Matrix& actorInverse,
        const Leg& leg,
        const EnvironmentSurfaceQuery::SurfaceHit& surface) const;
    // 低い面へ伸ばしても届かない足があれば、届く高さまで腰から上を下げる。下げた場合は true。
    bool LowerPelvisToReach(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        const DirectX::SimpleMath::Matrix& actorWorld,
        const DirectX::SimpleMath::Matrix& actorInverse,
        const std::array<std::optional<EnvironmentSurfaceQuery::SurfaceHit>, 2>& surfaces,
        float deltaTime);

    // フレームごとの接地判定と脚の補正。
    // 見つかった接地面へ、片脚の位置・向き・接触補正を順に適用する。
    bool ApplyLeg(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        const DirectX::SimpleMath::Matrix& actorWorld,
        const DirectX::SimpleMath::Matrix& actorInverse,
        const Leg& leg,
        const EnvironmentSurfaceQuery::SurfaceHit& surface) const;

    // Two-Bone IKで足首を指定位置へ移動する。
    bool SolveLegToFootTarget(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        const Leg& leg,
        const DirectX::SimpleMath::Vector3& desiredFootPosition) const;
    // 足の上方向と前方向を接地面に合わせる。
    void AlignFootToSurface(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        const Leg& leg,
        const DirectX::SimpleMath::Vector3& surfaceNormal,
        float rotationWeight) const;
    // 足の回転後にずれたつま先の接触位置を再補正する。
    void CorrectFootContactAfterRotation(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        const DirectX::SimpleMath::Matrix& actorWorld,
        const DirectX::SimpleMath::Matrix& actorInverse,
        const EnvironmentSurfaceQuery::SurfaceHit& surface,
        const Leg& leg,
        float positionWeight,
        float rotationWeight) const;

    // 座標空間の変換。
    // ローカルポーズからモデル空間のグローバル行列を構築する。
    static std::vector<DirectX::SimpleMath::Matrix> BuildModelGlobals(
        const Skeleton& skeleton,
        const std::vector<DirectX::SimpleMath::Matrix>& localPose);
    // 補正済みのモデル空間行列をローカルポーズへ書き戻す。
    static void WriteLocalPoseFromModelGlobals(
        const Skeleton& skeleton,
        const std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        std::vector<DirectX::SimpleMath::Matrix>& localPose);

    // 数学・階層処理の補助関数。
    // 2つの方向ベクトル間の回転を求める。
    static DirectX::SimpleMath::Quaternion RotationBetween(
        const DirectX::SimpleMath::Vector3& from,
        const DirectX::SimpleMath::Vector3& to);
    // 指定ボーン以下のサブツリーを支点まわりに回転する。
    static void RotateSubtree(
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& modelGlobals,
        int rootIndex,
        const DirectX::SimpleMath::Vector3& pivot,
        const DirectX::SimpleMath::Quaternion& rotation);
    // 指定ノードが対象ボーンのサブツリーに含まれるか判定する。
    static bool IsInSubtree(const Skeleton& skeleton, int nodeIndex, int rootIndex);
};
