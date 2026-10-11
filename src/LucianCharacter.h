#pragma once

#include "ModelAppearance.h"

#include "PlayableCharacterBase.h"
#include "LucianDrone.h"
#include "LucianSword.h"
#include "LucianAnimationController.h"
#include "SkinningPalette.h"
#include "SkinnedModel.h"
#include "Shader.h"
#include "SceneLightingSettings.h"

class GameObjectCollection;
class CollisionSystem;

// Lucian 本体。操作と行動の判断を担当し、専用の武器を直接所有する。
class LucianCharacter final : public PlayableCharacterBase
{
public:
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    LucianAnimationController& GetAnimationController() { return m_Animation; }
    const LucianAnimationController& GetAnimationController() const { return m_Animation; }
    // objects は所属シーンの集合。Lucian が破棄されるまで有効でなければならない。
    LucianCharacter(int maxHealth, GameObjectCollection& objects, CollisionSystem& collision);
    bool Initialize(std::string& error);
    void SetTransform(const Transform& transform) override;
    void Update(float deltaTime) override;
    void Draw() override;
    void FireDrone();
    void AttackWithSword();

protected:
    void OnDeath() override;

private:
    void UpdateLocomotion(float deltaTime);
    void UpdateWeapons(float deltaTime);
    void BindFaceSDF();
    ModelAppearance m_Appearance;
    // 集合の所有権は持たない。発射した弾の登録先としてだけ利用する。
    GameObjectCollection& m_Objects;
    CollisionSystem& m_Collision;
    ColliderId m_BodyColliderId = 0;
    // 共有モデルより先に、モデルの骨格を参照する AnimationController を破棄する宣言順。
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Texture> m_AreaMaskTexture;
    std::shared_ptr<const Texture> m_FaceSDFTexture;
    int m_HeadNodeIndex = -1;
    // V1 Lucian の近距離・遠距離フェード。
    AlphaDitherParams m_AlphaDitherParams{0.0f, 1.05f, 50.0f, 55.0f, 4.0f};
    LucianAnimationController m_Animation;
    SkinningPalette m_SkinningPalette;
    // 武器は Lucian と同じ寿命を持つ。Game や共通キャラクター基底には置かない。
    LucianDrone m_Drone;
    LucianSword m_Sword;
};
