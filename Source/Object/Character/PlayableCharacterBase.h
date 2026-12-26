#pragma once

#include <optional>
#include <string>
#include <vector>
#include "Object/Character/CharacterBase.h"
#include "Camera/GameplayCameraSettings.h"
#include "Object/Character/ActionHint.h"

class Camera;
struct VictoryAnimationSettings;

/// 本機設定のうち、キャラクターの見た目の選択。
struct CharacterAppearancePreferences
{
    // スカートを骨のばねで揺らす。false は布の揺れ。
    bool IsSkirtBoneSpringEnabled = false;
};

/// 再使用を待っている特殊攻撃の表示値。
struct SpecialCooldown
{
    // 表示を添えるワールド座標。
    DirectX::SimpleMath::Vector3 Position{};
    float RemainingSeconds = 0.0f;
    // 全体に対する残りの割合。1 で始まり 0 で終わる。
    float RemainingRatio = 0.0f;
};

/// プレイヤーが操作するキャラクターの抽象基底。
/// 入力に対する行動と外見は、具体的なキャラクターが実装する。
class PlayableCharacterBase : public CharacterBase
{
public:
    /// キャラクター自身と Game の操作許可は別に保持する。
    void SetInputEnabled(bool isEnabled) { m_IsInputEnabled = isEnabled; }
    void SetGameInputEnabled(bool isEnabled) { m_IsGameInputEnabled = isEnabled; }
    bool IsInputEnabled() const { return m_IsInputEnabled && m_IsGameInputEnabled; }
    /// ヒットストップ中は更新が止まるため、Game がその間だけ毎フレーム呼ぶ。押した操作を再開後に使うかはキャラクターが決める。
    virtual void LatchInputDuringHitStop() {}
    /// 更新前にゲームプレイカメラを借用する。カメラが使われていない場合は nullptr を渡し、移動の基準角も消す。
    void SetGameplayCamera(const Camera* camera, std::optional<float> movementYaw = std::nullopt)
    {
        m_GameplayCamera = camera;
        m_GameplayMovementYaw = camera ? movementYaw : std::nullopt;
    }
    /// 借用中のゲームプレイカメラ。演出中などカメラが使われていなければ nullptr。
    const Camera* GetGameplayCamera() const { return m_GameplayCamera; }
    /// Game が毎フレーム渡す本機の選択値。見た目の選択を持つキャラクターだけが読む。
    virtual void ApplyAppearancePreferences(const CharacterAppearancePreferences& preferences) { (void)preferences; }
    /// カメラが必要とするロックオン情報。対象を持たないキャラクターは既定値を返す。
    virtual std::optional<DirectX::SimpleMath::Vector3> GetLockOnTargetPosition() const { return std::nullopt; }
    /// ゲームプレイカメラの支点を主役の位置からずらすワールド座標の差分。既定値はゼロ。
    virtual DirectX::SimpleMath::Vector3 GetCameraPivotOffset() const { return DirectX::SimpleMath::Vector3::Zero; }
    virtual std::optional<DirectX::SimpleMath::Vector3> GetLockOnCandidatePosition() const { return std::nullopt; }
    virtual std::uint64_t GetLockOnTargetId() const { return 0; }
    virtual const CameraLockFramingSettings& GetCameraLockFramingSettings() const
    {
        static const CameraLockFramingSettings settings{};
        return settings;
    }
    /// UI へは操作の値だけを渡し、具体キャラクターの型を公開しない。
    /// outHints の内容を毎回置き換える。呼び出し側の配列は再利用できる。
    virtual void GetActionHints(std::vector<ActionHint>& outHints) const { outHints.clear(); }
    virtual bool IsJustEvadeMessageVisible() const { return false; }
    /// 特殊攻撃の再使用待ち。待っていなければ nullopt。
    virtual std::optional<SpecialCooldown> GetSpecialCooldown() const { return std::nullopt; }
    virtual float GetGameTimeScale() const { return 1.0f; }
    /// 場面が勝利演出を始める前に、指定したアニメーションを使えるか確認する。
    virtual bool CanBeginVictory(const VictoryAnimationSettings& settings) const { (void)settings; return false; }
    virtual bool BeginVictory(const VictoryAnimationSettings& settings) { (void)settings; return false; }
    virtual void UpdateVictory(float deltaTime) { (void)deltaTime; }
    virtual bool IsVictoryFinished() const { return true; }
    /// 勝利の決めポーズを最後の姿勢まで進める。演出を飛ばした時に使う。
    virtual void FinishVictory() {}
    /// 演出用に、行動と動きを止めてその場所へ立たせる。yawRadians は 0 で -Z を向く。
    virtual bool PlaceForPresentation(const DirectX::SimpleMath::Vector3& position, float yawRadians)
    { (void)position; (void)yawRadians; return false; }
    /// 演出で出せる技か。
    virtual bool CanPlayPresentationAction(const std::string& name) const { (void)name; return false; }
    /// 操作を止めたまま技を一つ出し、holdSeconds の間は押し続けたことにする。今は出せなければ false。
    virtual bool PlayPresentationAction(const std::string& name, float holdSeconds) { (void)name; (void)holdSeconds; return false; }
    /// 場面が死亡後の処理へ進めるときに true。既定では体力が 0 以下になった時点。
    virtual bool IsDeathPresentationFinished() const { return GetHealth() <= 0; }
    /// 区画が切り替わったときに場面が呼ぶ。移動の制約と入力の扱いはキャラクターが決める。
    virtual void ApplyAreaMovementSettings(const AreaMovementSettings& settings, bool isCameraMovementBasisChanged) = 0;

protected:
    explicit PlayableCharacterBase(int maxHealth) : CharacterBase(maxHealth, Faction::Ally) {}
    // Game が渡す移動の水平基準。nullopt ならカメラの視線から求める。
    std::optional<float> GetGameplayMovementYaw() const { return m_GameplayMovementYaw; }
private:
    bool m_IsInputEnabled = true;
    bool m_IsGameInputEnabled = true;
    const Camera* m_GameplayCamera = nullptr;
    std::optional<float> m_GameplayMovementYaw;
};
