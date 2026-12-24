/// @file
/// @brief 走行中の折り返しに、素材から取り出した腰の移動と回転を適用する。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// ===== 走行転向（RunTurn180、折り返し）=====
// 走っている向きから大きく反対へ倒したとき、素材の踏み返し・旋回をそのまま Actor の移動と向きにする（Root Motion）。
// 素材の Hips の動きの取り出しと姿勢の補正は LucianAnimationController、ワールドへの変換はこのファイルが行う。

// ===== 開始 =====

bool LucianActionController::BeginRunTurn()
{
    if (!BeginActionAnimation(ActionState::RunTurn180)) return false;

    InitializeActionState(ActionState::RunTurn180);
    m_HasRunIntent = m_HasMoveInput && !m_IsWalkRequested;
    ResetForActionStart();
    BeginActionEvents(true);
    return true;
}

// 直前まで走っていた向き（放してから DirectionMemorySeconds の間は覚えている）と、今の入力の向きを比べる。
// 内積が DirectionDot 以下（既定は大きく反対）なら折り返す。歩きでは折り返さない。
bool LucianActionController::CanStartRunTurn(const Vector3& direction) const
{
    // 走行と同じく区域切り替え直後の方向保持を通す。保持中にカメラ・軸の変化で入力の向きが反転しても、折り返しと見なさない。
    Vector3 horizontal = m_Character.GetLocomotionMoveDirection(direction);
    horizontal.y = 0.0f;
    if (m_IsWalkRequested || m_RunDirectionMemorySeconds <= 0.0f || !HasDirection(horizontal)) return false;

    horizontal.Normalize();
    return m_PreviousRunDirection.Dot(horizontal) <= m_Character.m_ActionSettings.RunTurn180.DirectionDot;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

void LucianActionController::UpdateRunTurn(const Input&)
{
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

// 素材の旋回をそのまま向きへ、Hips の移動を水平速度にする。
void LucianActionController::MoveRunTurn(MoveStep& step)
{
    step.Velocity = UpdateRootMotionRotationAndVelocity(step.RootMotionTranslation, step.RootMotionYaw, step.DeltaTime);
}

// ===== 細部 =====

// ----- 走行転向・止まる演出の共通：素材の Hips の動きを Actor へ渡す -----
// translation は素材のモデル空間での今回の Hips の水平移動、yaw は今回の旋回（RunTurn180 だけ。RunToStop は 0）。
// 旋回はそのまま Actor の向きへ足す。移動はワールドの速度にして返し、呼び出し側が当たり判定付きの移動に使う。
Vector3 LucianActionController::UpdateRootMotionRotationAndVelocity(const Vector3& translation, float yaw, float deltaTime)
{
    Vector3 rotation = m_Character.GetWorldRotation();
    rotation.y += yaw;
    m_Character.SetWorldRotation(rotation);
    if (deltaTime <= 0.0f) return Vector3::Zero;

    // 素材の Hips の位置は「素材を始めたときの体の向き」を基準にした座標で書かれている（素材の中で回った分も含む）。
    // そのため今の向きではなく開始時の向き（m_ActionStartYaw）で回す。今の向きで回すと、旋回の分だけ移動方向が二重に曲がる。
    return Vector3::TransformNormal(
        translation,
        Matrix::CreateScale(m_Character.GetWorldScale()) * Matrix::CreateRotationY(m_ActionStartYaw)) / deltaTime;
}

// 混合元の姿勢は Actor の座標系で保存されている。走行転向は今回の更新で Actor を回して動かすため、
// 補正しないと保存した姿勢まで一緒に回り、混合中の体が一瞬ねじれる・ずれる。
// 移動前のワールド行列 × 移動後の逆行列で、混合元を移動後の座標系へ置き直す。
// 呼び出しは通常状態の選択後。同じ更新で転向が終わって次の素材へ混合を始めた場合も、前の姿勢を保つ。
void LucianActionController::RebaseRunTurnBlend(const Matrix& worldBeforeMovement)
{
    const Matrix correction = worldBeforeMovement * m_Character.GetWorldMatrix().Invert();
    if (m_Character.m_AnimationController.GetAnimationState() != LucianAnimationState::RunTurn180)
    {
        m_Character.m_AnimationController.RebaseBlendSource(correction);
    }
    else
    {
        m_Character.m_AnimationController.RebaseEarlyBlendSource(correction);
    }
}
