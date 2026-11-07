#pragma once

#include <cstdint>
#include <optional>
#include <SimpleMath.h>

#include "Camera/GameplayCameraSettings.h"

class Camera;
class CharacterBase;
class ObjectManager;

// 対象の選択条件と、ロック中のカメラ構図。
struct LucianLockOnSettings
{
    float AcquireDistance = 0.0f;
    float ReleaseDistance = 0.0f;
    float SwitchStickDeadZone = 0.0f;
    CameraLockFramingSettings CameraFraming{};
};

// Lucian が直接所有する。対象は所有せず、Id から毎回検索する。
class LucianLockOn final
{
public:
    LucianLockOn(const CharacterBase& character, const ObjectManager& objects);
    void SetSettings(const LucianLockOnSettings& settings) { m_Settings = settings; }
    const LucianLockOnSettings& GetSettings() const { return m_Settings; }
    std::uint64_t GetTargetId() const { return m_TargetId; }
    std::optional<DirectX::SimpleMath::Vector3> GetTargetPosition() const;
    std::optional<DirectX::SimpleMath::Vector3> GetCandidatePosition(const Camera* camera) const;
    // ロック中なら解除し、未ロックなら画面中央に近い敵を選ぶ。解除・取得のどちらでも true。
    bool Toggle(const Camera* camera);
    // 画面上で左右に隣り合う候補へ切り替える。対象が変わらなかった時は false。
    bool ChangeTarget(bool isNext, const Camera* camera);
    void Clear() { m_TargetId = 0; }
    // 対象が失効したフレームに true。死亡・削除時は次の候補も探す。
    bool Update(const Camera* camera);

private:
    bool IsCandidate(const CharacterBase& targetCharacter, float maxDistance) const;
    // 0 は初期対象の選択。負の値は画面の左、正の値は右へ切り替える。
    std::uint64_t SelectTarget(int switchDirection, const Camera* gameplayCamera) const;
    // Lucian と世界の借用。Lucian の生存中は両方とも有効。
    const CharacterBase& m_Character;
    const ObjectManager& m_Objects;
    LucianLockOnSettings m_Settings{};
    std::uint64_t m_TargetId = 0;
};
