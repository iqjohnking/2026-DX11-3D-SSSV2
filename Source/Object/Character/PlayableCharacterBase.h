#pragma once

#include <optional>
#include <vector>
#include "Object/Character/CharacterBase.h"
#include "Camera/GameplayCameraSettings.h"
#include "Object/Character/ActionHint.h"

class Camera;
struct VictorySettings;
struct PlayerPreferencesData;

// プレイヤーが操作するキャラクターの抽象基底。
// 入力に対する行動と外見は、具体的なキャラクターが実装する。
class PlayableCharacterBase : public CharacterBase
{
public:
    // キャラクター自身と Game の操作許可は別に保持する。
    void SetInputEnabled(bool isEnabled) { m_IsInputEnabled = isEnabled; }
    void SetGameInputEnabled(bool isEnabled) { m_IsGameInputEnabled = isEnabled; }
    bool IsInputEnabled() const { return m_IsInputEnabled && m_IsGameInputEnabled; }
    // Game が更新前に渡す借用。自由カメラ中は nullptr にする。
    void SetGameplayCamera(const Camera* camera, std::optional<float> movementYaw = std::nullopt)
    {
        m_GameplayCamera = camera;
        m_GameplayMovementYaw = camera ? movementYaw : std::nullopt;
    }
    // Game が毎フレーム渡す本機の選択値。見た目の選択を持つキャラクターだけが読む。
    virtual void ApplyPlayerPreferences(const PlayerPreferencesData& preferences) { (void)preferences; }
    // カメラが必要とするロックオン情報。対象を持たないキャラクターは既定値を返す。
    virtual std::optional<DirectX::SimpleMath::Vector3> GetLockOnTargetPosition() const { return std::nullopt; }
    // ゲームプレイカメラの支点を主役の位置からずらすワールド空間の量。ずらしは各キャラクターが滑らかに変化させる。
    virtual DirectX::SimpleMath::Vector3 GetCameraPivotOffset() const { return DirectX::SimpleMath::Vector3::Zero; }
    // 動作の特殊運鏡。混合の重みを掛け終えた量で、運鏡がなければ全て 0。
    virtual CameraShotOffset GetCameraShotOffset() const { return {}; }
    virtual std::optional<DirectX::SimpleMath::Vector3> GetLockOnCandidatePosition() const { return std::nullopt; }
    virtual std::uint64_t GetLockOnTargetId() const { return 0; }
    virtual const CameraLockFramingSettings& GetCameraLockFramingSettings() const
    {
        static const CameraLockFramingSettings settings{};
        return settings;
    }
    // UI へは操作の値だけを渡し、具体キャラクターの型を公開しない。
    // 呼び出し側の配列を再利用して毎フレームの確保を避ける。outHints は毎回作り直す。
    virtual void GetActionHints(std::vector<ActionHint>& outHints) const { outHints.clear(); }
    virtual bool IsJustEvadeMessageVisible() const { return false; }
    virtual float GetGameTimeScale() const { return 1.0f; }
    // 場面の演出入口。通常の入力・戦闘更新とは分けて呼ぶ。
    virtual bool CanBeginVictory(const VictorySettings& settings) const { (void)settings; return false; }
    virtual bool BeginVictory(const VictorySettings& settings) { (void)settings; return false; }
    virtual void UpdateVictory(float deltaTime) { (void)deltaTime; }
    virtual bool IsVictoryFinished() const { return true; }
    // 死亡した後、キャラクター固有の死亡演出が終わったら true。
    virtual bool IsDeathPresentationFinished() const { return GetHealth() <= 0; }
    DirectX::SimpleMath::Vector3 GetMoveDirection() const;
    DirectX::SimpleMath::Vector3 GetLocomotionMoveDirection(
        const DirectX::SimpleMath::Vector3& inputDirection) const;
    void ApplyAreaMovementSettings(const AreaMovementSettings& settings, bool isCameraMovementBasisChanged);

protected:
    explicit PlayableCharacterBase(int maxHealth) : CharacterBase(maxHealth, Faction::Ally) {}
    void UpdateAreaMovementInput(float deltaTime);
    const Camera* GetGameplayCamera() const { return m_GameplayCamera; }
private:
    bool m_IsInputEnabled = true;
    bool m_IsGameInputEnabled = true;
    const Camera* m_GameplayCamera = nullptr;
    std::optional<float> m_GameplayMovementYaw;
    DirectX::SimpleMath::Vector3 BuildMoveDirection() const;
    DirectX::SimpleMath::Vector3 m_LastMoveInput{};
    DirectX::SimpleMath::Vector3 m_LastMoveDirection{};
    DirectX::SimpleMath::Vector3 m_HeldMoveInput{};
    DirectX::SimpleMath::Vector3 m_HeldMoveDirection{};
    float m_DirectionHoldRemaining = 0.0f;
};
