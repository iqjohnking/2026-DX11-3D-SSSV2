/// @file
/// @brief ジャスト回避後の反撃を始め、空中移動、接地と専用の遷移を処理する。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

bool LucianActionController::BeginJustEvadeAttack()
{
    if (!BeginActionAnimation(ActionState::JustEvadeAttack)) return false;

    // 反撃が正式に始まったら、残りのスローを解除する。
    StopSlowMotion();

    InitializeActionState(ActionState::JustEvadeAttack);
    FaceJustEvadeTarget();
    ResetForActionStart();
    m_HasRunIntent = false;
    EnterSwordAttack(Vector3::Zero);
    const LucianJustEvadeAttackSettings& settings = m_Character.m_ActionSettings.JustEvadeAttackLift;
    // 主役は動作終了まで浮く。敵が落ち始める時刻は別に設定する。
    const float holdSeconds = GetCurrentPhaseDurationSeconds() - settings.RiseSeconds;
    m_Character.m_AttackColliders.BeginLaunch();
    // 主役も敵と同じ高さへ跳ぶ。攻撃は JSON の HitboxOn／HitboxOff で開く範囲判定が与える。
    m_Character.GetMovement().StartLift(settings.RiseHeight, settings.RiseSeconds, holdSeconds);
    // 前半の間は、姿を消し、本体の剣を隠して分身だけを振る。終われば姿が戻る。
    m_Character.m_PhantomSwords.Begin(settings.InvisibleSeconds, true, m_Character.m_Sword);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

void LucianActionController::UpdateJustEvadeAttack(const Input&)
{
    if (!IsPhaseFinished()) return;

    // 斬り終えたら通常の空中（AirIdle・重力・操作あり）へ戻す。敵は浮かせたままにし、空中攻撃へつなげる。
    FinishAction(false, LiftedEnemies::Keep);
}

// 高さは開始時の浮遊（StartLift）が決める。水平には動かない。
void LucianActionController::MoveJustEvadeAttack(MoveStep& step)
{
    m_Character.GetMovement().Update(m_Character, step.StageCollision, {}, step.DeltaTime);
}

// 浮いたまま斬るため、接地では終えない。終わりは UpdateJustEvadeAttack が決める。
bool LucianActionController::CheckGroundJustEvadeAttack(const MovementInput&)
{
    return true;
}

// 終了先は予告しない。
void LucianActionController::SelectJustEvadeAttackEarlyTransition(const Input&, EarlyTransitionTarget& earlyTransitionTarget) const
{
    earlyTransitionTarget.Animation.reset();
}

// ===== 細部 =====

// 終了処理（FinishAction）から呼ぶ。浮遊と分身を止め、浮かせた敵を放すか残すかを決める。
void LucianActionController::EndJustEvadeAttack(LiftedEnemies liftedEnemies)
{
    m_Character.GetMovement().StopLift();
    m_Character.m_PhantomSwords.End(m_Character.m_Sword);
    m_Character.EndJustEvadeAttackLaunch(liftedEnemies == LiftedEnemies::Release);
}
