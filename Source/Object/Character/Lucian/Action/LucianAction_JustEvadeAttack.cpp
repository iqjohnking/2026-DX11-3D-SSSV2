#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>

#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/ObjectManager.h"

using Vector3 = DirectX::SimpleMath::Vector3;

bool LucianActionController::BeginJustEvadeAttack()
{
    if (!BeginActionAnimation(ActionState::JustEvadeAttack)) return false;

    // 反撃が正式に始まったら、残りのスローを解除する。
    StopSlowMotion();

    InitializeActionState(ActionState::JustEvadeAttack);
    ResetForActionStart();
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = false;
    EnterSwordAttack(Vector3::Zero);
    const LucianJustEvadeAttackSettings& settings = m_Character.m_JustEvadeAttackSettings;
    // 「ハッ！」と一気に上がり、動作の終わりまでその高さで浮く。敵は同じ上がり方で、主役が戻った後も EnemyHoldSeconds だけ浮く。
    const float holdSeconds = std::max(GetCurrentPhaseDurationSeconds() - settings.RiseSeconds, 0.0f);
    // 範囲判定をこのフレームだけ開き、捕まえた敵を浮かせる（LucianCharacter::OnCollision の Launch）。
    m_Character.m_JustEvadeLiftedIds.clear();
    m_Character.m_JustEvadeLiftHoldSeconds = holdSeconds + settings.EnemyHoldSeconds;
    m_Character.OpenJustEvadeArea(LucianCharacter::JustEvadeAreaMode::Launch);
    m_Character.EndJustEvadeAreaWindow();
    // 主役も敵と同じ高さへ跳ぶ。攻撃は JSON の HitboxOn／HitboxOff で開く範囲判定が与える。
    m_Character.GetMovement().StartLift(settings.RiseHeight, settings.RiseSeconds, holdSeconds);
    // 前半の間は、姿を消し、本体の剣を隠して分身だけを振る。終われば姿が戻る。
    m_Character.m_SwordSlashes.Begin(settings.InvisibleSeconds, true, m_Character.m_Sword);
    BeginActionEvents(true);
    return true;
}

void LucianActionController::ApplyJustEvadeAttackMovement(const StageCollisionData& collision, float deltaTime)
{
    m_Character.GetMovement().Update(m_Character.GetTransform(), collision, Vector3::Zero, false, deltaTime);
}

void LucianActionController::EndJustEvadeAttack(bool isReleasingEnemies)
{
    m_Character.GetMovement().StopLift();
    m_Character.m_SwordSlashes.End(m_Character.m_Sword);
    m_Character.DisableJustEvadeArea();
    // Launch で浮かせた敵の浮遊を止める。
    if (isReleasingEnemies)
    {
        for (std::uint64_t id : m_Character.m_JustEvadeLiftedIds)
        {
            ObjectBase* object = m_Character.m_Objects.FindObject(id);
            CharacterBase* target = dynamic_cast<CharacterBase*>(object);
            if (target)
            {
                target->StopLift();
            }
        }
    }
    m_Character.m_JustEvadeLiftedIds.clear();
}

void LucianActionController::UpdateJustEvadeAttack()
{
    if (!IsPhaseFinished()) return;

    // 斬り終えたら通常の空中（AirIdle・重力・操作あり）へ戻す。敵は浮かせたままにし、空中攻撃へつなげる。
    // ここで浮かせた敵の一覧を消すため、FinishAction の終了処理は敵を降ろさない。
    EndJustEvadeAttack(false);
    FinishAction();
}
