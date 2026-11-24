#pragma once

#include <atomic>
#include <cstdint>
#include <span>

#include <memory>
#include <string>
#include <SimpleMath.h>
#include "Collision/AttackSettings.h"
#include "Graphics/Material/ModelAppearance.h"

class Skeleton;
class StaticModel;
class Shader;
class LucianSwordTrail;
struct BoundingCapsule;
struct AlphaDitherParams;

// 握持と背中収納の取り付け値。位置は各ノード基準、角度は度。調整値は assets/settings/lucian.json に置く。
struct LucianSwordSettings
{
    DirectX::SimpleMath::Vector3 GripPosition{};
    DirectX::SimpleMath::Vector3 GripRotationDegrees{};
    DirectX::SimpleMath::Vector3 BackPosition{};
    DirectX::SimpleMath::Vector3 BackRotationDegrees{};
    // 背中への追従の速さ（1/秒）。値が大きいほど速く近づく。
    float BackFollowSpeed = 0.0f;
    // 命中点に出す粒子効果の名前（assets/settings/particles.json）。空なら出さない。
    std::string HitEffect;
};

// Lucian が所有する近接武器。本体から受け取った骨の姿勢へ取り付ける。
class LucianSword final
{
public:
    // 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(const Skeleton& skeleton, const LucianSwordSettings& settings, std::string& error);
    void Update(
        const DirectX::SimpleMath::Matrix& characterWorld,
        const DirectX::SimpleMath::Matrix& gripNodeModel,
        const DirectX::SimpleMath::Matrix& backNodeModel,
        bool isInCombatMode,
        float deltaTime);
    void Attack();
    void BeginFrame() { m_IsAttackWindowPassedThisFrame = m_IsAttackHitboxEnabled; }
    // 判定は剣身に沿ったカプセル。radius は動作ごとの太さ（ワールド単位）。strength は軌跡の見た目の選択に使う。
    void EnableAttackHitbox(float radius, HitStrength strength);
    void EndAttackHitboxWindow() { m_IsAttackHitboxEnabled = false; }
    void DisableAttackHitbox() { m_IsAttackHitboxEnabled = m_IsAttackWindowPassedThisFrame = false; }
    // 有効な攻撃フレームだけ true を返す。false の時は出力を変更しない。
    bool TryGetAttackCollider(BoundingCapsule& outCapsule) const;
    // 斬撃の向き（正規化済み）。切っ先の移動方向で、止まっている間と抜刀直後は剣身の向き（刀根から切っ先）。
    DirectX::SimpleMath::Vector3 GetSwingDirection() const;
    // 剣は主役の付属物。距離フェードは主役が使っているものをそのまま受け取り、独自の設定は持たない。
    void Draw(const AlphaDitherParams& alphaDither, float cameraOpacity, const DirectX::SimpleMath::Matrix& visualOffset);
    void DrawShadow(const DirectX::SimpleMath::Matrix& visualOffset);
    // 本体と別の姿勢（反撃の分身など）に同じ剣を描く。pose は拡縮を含まないワールドの姿勢。
    void DrawCopies(std::span<const DirectX::SimpleMath::Matrix> poses, const AlphaDitherParams& alphaDither, float cameraOpacity);
    void DrawCopiesShadow(std::span<const DirectX::SimpleMath::Matrix> poses);
    // pose の剣身を軌跡へ加える。streamId ごとに別の一本として引く（0 は本体の剣）。
    void AddTrailSample(const DirectX::SimpleMath::Matrix& pose, std::uint64_t streamId);
    void EndTrail(std::uint64_t streamId);
    void SetOutline(const OutlineSettings& outline) { m_Appearance.Outline = outline; }
    // 軌跡の寿命は延長しない。軌跡は ObjectManager が所有する。
    void SetTrail(const std::shared_ptr<LucianSwordTrail>& trail) { m_Trail = trail; }
    // 剣に貼る特效の姿勢。localOffset は剣身の根元からの剣の局部座標。向きは局所 Y が刀身方向（根元から切っ先）。
    void GetEffectPose(const DirectX::SimpleMath::Vector3& localOffset, DirectX::SimpleMath::Vector3& outPosition,
        DirectX::SimpleMath::Quaternion& outRotation) const;
    int GetGripNodeIndex() const { return m_GripNodeIndex; }
    int GetBackNodeIndex() const { return m_BackNodeIndex; }

private:
    // m_World が決まった後の処理。剣身の両端を求め、切っ先の速度と軌跡を更新する。
    void OnPoseUpdated(bool isInCombatMode, float deltaTime);
    // 判定の窓が開いている間、その姿勢の刀根と切っ先を軌跡へ渡す。
    void UpdateTrail(float deltaTime);
    // 切っ先の移動速度を更新する。deltaTime が 0 の呼び出しは姿勢だけ記録し、速度は変えない。
    void UpdateTipVelocity(bool isInCombatMode, float deltaTime);
    std::shared_ptr<const StaticModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    ModelAppearance m_Appearance;
    LucianSwordSettings m_Settings{};
    DirectX::SimpleMath::Matrix m_World = DirectX::SimpleMath::Matrix::Identity;
    DirectX::SimpleMath::Matrix m_BackSmoothedModel = DirectX::SimpleMath::Matrix::Identity;
    int m_GripNodeIndex = -1;
    int m_BackNodeIndex = -1;
    bool m_IsBackFollowInitialized = false;
    bool m_IsAttackHitboxEnabled = false;
    // 一フレームで On と Off を通過した窓も、そのフレームの衝突判定へ渡す。
    bool m_IsAttackWindowPassedThisFrame = false;
    // 剣身の両端（剣モデルの座標）。モデルを囲む箱の最も長い軸に沿って、柄頭から切っ先まで。
    DirectX::SimpleMath::Vector3 m_BladeLocalStart{};
    DirectX::SimpleMath::Vector3 m_BladeLocalEnd{};
    float m_AttackHitboxRadius = 0.0f;
    // 剣身の両端のワールド座標。m_World が変わるたびに OnPoseUpdated で求める。
    DirectX::SimpleMath::Vector3 m_BladeWorldStart{};
    DirectX::SimpleMath::Vector3 m_BladeWorldEnd{};
    // 切っ先の、本体の位置からの相対座標と速度（単位/秒）。握りと背中の切り替え直後は、姿勢の飛びを速度にしないよう測り直す。
    DirectX::SimpleMath::Vector3 m_PreviousTip{};
    DirectX::SimpleMath::Vector3 m_TipVelocity{};
    bool m_HasPreviousTip = false;
    bool m_WasInCombatMode = false;
    HitStrength m_AttackStrength = HitStrength::None;
    std::weak_ptr<LucianSwordTrail> m_Trail;
    DirectX::SimpleMath::Matrix m_CharacterWorld = DirectX::SimpleMath::Matrix::Identity;
};
